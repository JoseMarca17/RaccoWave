#include "ir_module.h"
#include "../../core/config_pins.h"
#include "../../core/module_mgr.h"
#include "../../core/protocol/protocol.h"
#include <IRutils.h>

// Adapted from Bruce firmware/src/modules/ir/ir_read.cpp
static const char *getParsedProtocolName(const decode_results &r) {
    switch (r.decode_type) {
        case decode_type_t::RC5: return (r.command > 0x3F) ? "RC5X" : "RC5";
        case decode_type_t::RC6: return "RC6";
        case decode_type_t::SAMSUNG: return "Samsung32";
        case decode_type_t::SONY:
            if (r.address > 0xFF) return "SIRC20";
            if (r.address > 0x1F) return "SIRC15";
            return "SIRC";
        case decode_type_t::NEC:
            return (r.address > 0xFF) ? "NECext" : "NEC";
        case decode_type_t::LG: return "LG";
        case decode_type_t::PANASONIC: return "Panasonic";
        case decode_type_t::UNKNOWN: return "RAW";
        default: return "UNKNOWN";
    }
}

void IrModule::appendCapabilities(JsonArray &caps) const {
    caps.add("ir_rx");
    caps.add("ir_tx");
    caps.add("ir_tx_raw");
    caps.add("ir_protocols");
}

void IrModule::setup() {
    pinMode(PIN_IR_TX, OUTPUT);
    digitalWrite(PIN_IR_TX, LOW);
    pinMode(PIN_IR_RX, INPUT_PULLUP);
}

void IrModule::stop() {
    if (_rxActive && _recv) {
        _recv->disableIRIn();
    }
    _rxActive = false;
    digitalWrite(PIN_IR_TX, LOW);
}

bool IrModule::handleCommand(
    uint8_t frameId,
    const char *cmd,
    JsonObjectConst args,
    JsonDocument &reply
) {
    (void)frameId;

    if (strcmp(cmd, "IR_STATUS") == 0) {
        reply["ok"] = true;
        reply["ir_tx_gpio"] = PIN_IR_TX;
        reply["ir_rx_gpio"] = PIN_IR_RX;
        reply["ir_rx_active"] = _rxActive;
        reply["raw_mode"] = _rxRaw;
        return true;
    }

    if (strcmp(cmd, "IR_RX_START") == 0) {
        if (!_recv) {
            _recv = new IRrecv(PIN_IR_RX, 512, 50);
        }
        _rxRaw = args["raw"] | false;
        _recv->enableIRIn();
        _rxActive = true;
        reply["ok"] = true;
        reply["ir_rx_active"] = true;
        reply["raw_mode"] = _rxRaw;
        return true;
    }

    if (strcmp(cmd, "IR_RX_STOP") == 0) {
        stop();
        reply["ok"] = true;
        reply["ir_rx_active"] = false;
        return true;
    }

    if (strcmp(cmd, "IR_PROTOCOLS") == 0) {
        reply["ok"] = true;
        JsonArray list = reply["protocols"].to<JsonArray>();
        list.add("NEC");
        list.add("Samsung32");
        list.add("Sony/SIRC");
        list.add("RC5");
        list.add("RC6");
        list.add("LG");
        list.add("Panasonic");
        list.add("RAW");
        return true;
    }

    if (strcmp(cmd, "IR_TX_RAW") == 0) {
        const uint16_t freqHz = static_cast<uint16_t>(args["freq_hz"] | 38000);
        JsonArrayConst timings = args["timings"].as<JsonArrayConst>();
        if (timings.isNull() || timings.size() == 0 || timings.size() > 512) {
            reply["ok"] = false;
            reply["error"] = "invalid_timings";
            return true;
        }
        if (!_send) {
            _send = new IRsend(PIN_IR_TX);
            _send->begin();
        }
        uint16_t rawBuf[512];
        const size_t count = timings.size();
        for (size_t i = 0; i < count; ++i) {
            rawBuf[i] = static_cast<uint16_t>(timings[i].as<uint32_t>());
        }
        const bool wasRx = _rxActive;
        if (wasRx && _recv) _recv->disableIRIn();
        _send->sendRaw(rawBuf, static_cast<uint16_t>(count), freqHz / 1000);
        if (wasRx && _recv) _recv->enableIRIn();

        reply["ok"] = true;
        reply["sent"] = count;
        reply["freq_hz"] = freqHz;
        return true;
    }

    if (strcmp(cmd, "IR_TX") == 0) {
        const char *proto = args["proto"] | "NEC";
        const uint64_t address = args["addr"] | 0ULL;
        const uint64_t command = args["cmd_val"] | 0ULL;
        const uint16_t bits = static_cast<uint16_t>(args["bits"] | 32);

        if (!_send) {
            _send = new IRsend(PIN_IR_TX);
            _send->begin();
        }
        const bool wasRx = _rxActive;
        if (wasRx && _recv) _recv->disableIRIn();

        bool ok = true;
        if (strcasecmp(proto, "NEC") == 0) {
            uint32_t data = static_cast<uint32_t>(_send->encodeNEC(address, command));
            _send->sendNEC(data, bits > 0 ? bits : 32);
        } else if (strcasecmp(proto, "SAMSUNG") == 0 || strcasecmp(proto, "Samsung32") == 0) {
            _send->sendSAMSUNG(command, bits > 0 ? bits : 32);
        } else if (strcasecmp(proto, "SONY") == 0 || strcasecmp(proto, "SIRC") == 0) {
            _send->sendSony(command, bits > 0 ? bits : 12);
        } else if (strcasecmp(proto, "RC5") == 0) {
            _send->sendRC5(command, bits > 0 ? bits : 12);
        } else if (strcasecmp(proto, "RC6") == 0) {
            _send->sendRC6(command, bits > 0 ? bits : 20);
        } else if (strcasecmp(proto, "LG") == 0) {
            _send->sendLG(command, bits > 0 ? bits : 28);
        } else if (strcasecmp(proto, "PANASONIC") == 0) {
            _send->sendPanasonic(static_cast<uint16_t>(address), static_cast<uint32_t>(command));
        } else {
            ok = false;
        }

        if (wasRx && _recv) _recv->enableIRIn();

        reply["ok"] = ok;
        if (!ok) reply["error"] = "unsupported_proto";
        return true;
    }

    return false;
}

void IrModule::tick() {
    if (!_rxActive || !_recv) return;
    if (!_recv->decode(&_results)) return;

    JsonDocument ev;
    ev["ev"] = "ir_rx";
    ev["proto"] = getParsedProtocolName(_results);
    ev["addr"] = _results.address;
    ev["cmd"] = _results.command;
    ev["bits"] = _results.bits;
    ev["value"] = static_cast<uint64_t>(_results.value);
    ev["repeat"] = _results.repeat;

    // Emit state bytes hex for long AC/stateful protocols (like Bruce parse_state_signal)
    if (hasACState(_results.decode_type) && _results.bits > 0) {
        const uint16_t bytes = (_results.bits + 7) / 8;
        const uint16_t cappedBytes = bytes > kStateSizeMax ? kStateSizeMax : bytes;
        char hexBuf[kStateSizeMax * 2 + 1];
        for (uint16_t i = 0; i < cappedBytes; ++i) {
            snprintf(hexBuf + i * 2, 3, "%02X", _results.state[i]);
        }
        hexBuf[cappedBytes * 2] = '\0';
        ev["state_hex"] = hexBuf;
    }

    if (_rxRaw || _results.decode_type == decode_type_t::UNKNOWN) {
        JsonArray raw = ev["raw"].to<JsonArray>();
        const uint16_t n = _results.rawlen > 1 ? _results.rawlen - 1 : 0;
        const uint16_t capped = n > 256 ? 256 : n;
        for (uint16_t i = 1; i <= capped; ++i) {
            raw.add(_results.rawbuf[i] * kRawTick);
        }
    }

    RwProtocol::emitEvent(ev);
    _recv->resume();
}

