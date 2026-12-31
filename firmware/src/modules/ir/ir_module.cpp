#include "ir_module.h"
#include "../../core/config_pins.h"

void IrModule::appendCapabilities(JsonArray &caps) const {
    caps.add("ir_rx");
    caps.add("ir_tx");
    caps.add("ir_tx_raw");
    caps.add("ir_protocols");
}

void IrModule::setup() {
    _tx.setup();
    _rx.setup();
}

void IrModule::stop() {
    _rx.stop();
    _tx.off();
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
        reply["ir_rx_active"] = _rx.isActive();
        reply["raw_mode"] = _rx.isRaw();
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

    if (strcmp(cmd, "IR_RX_START") == 0) {
        _rx.start(args["raw"] | false);
        reply["ok"] = true;
        reply["ir_rx_active"] = true;
        reply["raw_mode"] = _rx.isRaw();
        return true;
    }

    if (strcmp(cmd, "IR_RX_STOP") == 0) {
        stop();
        reply["ok"] = true;
        reply["ir_rx_active"] = false;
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
        uint16_t rawBuf[512];
        const size_t count = timings.size();
        for (size_t i = 0; i < count; ++i) {
            rawBuf[i] = static_cast<uint16_t>(timings[i].as<uint32_t>());
        }
        _rx.pause();
        _tx.sendRaw(rawBuf, static_cast<uint16_t>(count), freqHz);
        _rx.resume();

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

        _rx.pause();
        const bool ok = _tx.sendParsed(proto, address, command, bits);
        _rx.resume();

        reply["ok"] = ok;
        if (!ok) reply["error"] = "unsupported_proto";
        return true;
    }

    return false;
}

void IrModule::tick() {
    _rx.tick();
}
