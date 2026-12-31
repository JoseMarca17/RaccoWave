#include "cc1101_module.h"
#include "cc1101_radio.h"
#include "rf_freq_table.h"
#include "../../core/config_pins.h"
#include "../../core/module_mgr.h"
#include "../../core/spi_bus.h"
#include <ELECHOUSE_CC1101_SRC_DRV.h>

void Cc1101Module::appendCapabilities(JsonArray &caps) const {
    caps.add("cc1101_spectrum");
    caps.add("cc1101_diag");
    caps.add("cc1101_freqs");
    caps.add("cc1101_raw_rx");
    caps.add("cc1101_raw_tx");
    caps.add("cc1101_jam_detect");
}

void Cc1101Module::setup() {
    Cc1101Radio::setup();
}

void Cc1101Module::stop() {
    _spectrum.stop();
    _raw.stopRx();
    _jamDetect.stop();
    Cc1101Radio::setIdle();
}

bool Cc1101Module::handleCommand(
    uint8_t frameId,
    const char *cmd,
    JsonObjectConst args,
    JsonDocument &reply
) {
    (void)frameId;

    if (strcmp(cmd, "CC1101_STATUS") == 0) {
        reply["ok"] = true;
        reply["initialized"] = Cc1101Radio::isInitialized();
        reply["streaming"] = _spectrum.isActive();
        reply["version"] = Cc1101Radio::version();
        reply["freq_mhz"] = _freqMhz;
        reply["start_mhz"] = _spectrum.startMhz();
        reply["end_mhz"] = _spectrum.endMhz();
        reply["bins"] = _spectrum.bins();
        reply["settle_ms"] = _spectrum.settleMs();
        JsonObject pins = reply["pins"].to<JsonObject>();
        pins["sck"] = PIN_SPI_SCK;
        pins["miso"] = PIN_SPI_MISO;
        pins["mosi"] = PIN_SPI_MOSI;
        pins["csn"] = PIN_CC1101_CSN;
        pins["gdo0"] = PIN_CC1101_GDO0;
        return true;
    }

    if (strcmp(cmd, "CC1101_FREQS") == 0) {
        reply["ok"] = true;
        JsonArray freqs = reply["freqs"].to<JsonArray>();
        for (float f : SUBGHZ_FREQUENCY_LIST) freqs.add(f);
        return true;
    }

    if (strcmp(cmd, "CC1101_INIT") == 0) {
        ModuleManager::instance().prepareExclusive(this);
        _freqMhz = args["freq_mhz"] | _freqMhz;
        const bool ok = Cc1101Radio::init(_freqMhz, false);
        reply["ok"] = ok;
        reply["version"] = Cc1101Radio::version();
        if (!ok) reply["error"] = "cc1101_not_found";
        return true;
    }

    if (strcmp(cmd, "CC1101_DIAG") == 0) {
        SpiLockGuard guard;
        if (!guard.locked()) {
            reply["ok"] = false;
            reply["error"] = "spi_busy";
            return true;
        }
        SpiBus::selectCC1101();
        const uint8_t partnum = ELECHOUSE_cc1101.SpiReadStatus(CC1101_PARTNUM);
        const uint8_t ver = ELECHOUSE_cc1101.SpiReadStatus(CC1101_VERSION);
        const uint8_t marc = ELECHOUSE_cc1101.SpiReadStatus(CC1101_MARCSTATE) & 0x1F;
        SpiBus::deselectAll();
        reply["ok"] = (ver != 0x00 && ver != 0xFF);
        reply["partnum"] = partnum;
        reply["version"] = ver;
        reply["marcstate"] = marc;
        reply["freq_presets"] = sizeof(SUBGHZ_FREQUENCY_LIST) / sizeof(SUBGHZ_FREQUENCY_LIST[0]);
        return true;
    }

    if (strcmp(cmd, "CC1101_SPECTRUM_START") == 0) {
        ModuleManager::instance().prepareExclusive(this);
        stop();
        const bool ok = _spectrum.start(
            args["start_mhz"] | _spectrum.startMhz(),
            args["end_mhz"] | _spectrum.endMhz(),
            static_cast<uint8_t>(args["bins"] | 64U),
            static_cast<uint16_t>(args["settle_ms"] | 3U),
            static_cast<uint16_t>(args["frame_ms"] | 150U),
            args["binary"] | true
        );
        reply["ok"] = ok;
        reply["streaming"] = ok;
        reply["bins"] = _spectrum.bins();
        if (!ok) reply["error"] = "cc1101_not_found";
        return true;
    }

    if (strcmp(cmd, "CC1101_RAW_RX_START") == 0) {
        ModuleManager::instance().prepareExclusive(this);
        stop();
        _freqMhz = args["freq_mhz"] | _freqMhz;
        const bool ok = _raw.startRx(_freqMhz);
        reply["ok"] = ok;
        reply["freq_mhz"] = _freqMhz;
        if (!ok) reply["error"] = "cc1101_not_found";
        return true;
    }

    if (strcmp(cmd, "CC1101_RAW_TX") == 0) {
        ModuleManager::instance().prepareExclusive(this);
        stop();
        _freqMhz = args["freq_mhz"] | _freqMhz;
        JsonArrayConst timings = args["timings"].as<JsonArrayConst>();
        if (timings.isNull() || timings.size() == 0 || timings.size() > 256) {
            reply["ok"] = false;
            reply["error"] = "invalid_timings";
            return true;
        }
        const bool ok = _raw.replayTx(_freqMhz, timings, static_cast<uint8_t>(args["repeat"] | 1U));
        reply["ok"] = ok;
        reply["sent"] = ok ? timings.size() : 0;
        reply["freq_mhz"] = _freqMhz;
        if (!ok) reply["error"] = "cc1101_not_found";
        return true;
    }

    if (strcmp(cmd, "CC1101_JAM_DETECT_START") == 0) {
        ModuleManager::instance().prepareExclusive(this);
        stop();
        _freqMhz = args["freq_mhz"] | _freqMhz;
        const float threshold = args["threshold_db"] | 18.0f;
        const bool ok = _jamDetect.start(_freqMhz, threshold);
        reply["ok"] = ok;
        reply["freq_mhz"] = _freqMhz;
        reply["threshold_db"] = threshold;
        if (!ok) reply["error"] = "cc1101_not_found";
        return true;
    }

    if (strcmp(cmd, "CC1101_STOP") == 0 || strcmp(cmd, "CC1101_RAW_RX_STOP") == 0 ||
        strcmp(cmd, "CC1101_JAM_DETECT_STOP") == 0) {
        stop();
        reply["ok"] = true;
        reply["streaming"] = false;
        return true;
    }

    return false;
}

void Cc1101Module::tick() {
    _spectrum.tick();
    _raw.tickRx();
    _jamDetect.tick();
}
