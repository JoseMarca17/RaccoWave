#include "ir_rx.h"
#include "../../core/config_pins.h"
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

void IrRx::setup() {
    pinMode(PIN_IR_RX, INPUT_PULLUP);
}

void IrRx::start(bool rawMode) {
    if (!_recv) _recv = new IRrecv(PIN_IR_RX, 512, 50);
    _raw = rawMode;
    _recv->enableIRIn();
    _active = true;
}

void IrRx::stop() {
    if (_active && _recv) _recv->disableIRIn();
    _active = false;
}

void IrRx::pause() {
    if (_active && _recv) _recv->disableIRIn();
}

void IrRx::resume() {
    if (_active && _recv) _recv->enableIRIn();
}

void IrRx::tick() {
    if (!_active || !_recv) return;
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

    if (_raw || _results.decode_type == decode_type_t::UNKNOWN) {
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

