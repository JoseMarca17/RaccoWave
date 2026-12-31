#include "nrf24_module.h"
#include "nrf24_radio.h"
#include "../../core/config_pins.h"
#include "../../core/module_mgr.h"
#include "../../core/spi_bus.h"

void Nrf24Module::appendCapabilities(JsonArray &caps) const {
    caps.add("nrf24_spectrum");
    caps.add("nrf24_monitor");
    caps.add("nrf24_sniffer");
    caps.add("nrf24_diag");
    caps.add("nrf24_jam_detect");
}

void Nrf24Module::setup() {
    Nrf24Radio::setup();
}

void Nrf24Module::stop() {
    _spectrum.stop();
    _monitor.stop();
    _sniffer.stop();
    _jamDetect.stop();
    Nrf24Radio::stopListening();
}

bool Nrf24Module::handleCommand(
    uint8_t frameId,
    const char *cmd,
    JsonObjectConst args,
    JsonDocument &reply
) {
    (void)frameId;

    if (strcmp(cmd, "NRF24_STATUS") == 0) {
        reply["ok"] = true;
        reply["initialized"] = Nrf24Radio::isInitialized();
        reply["streaming"] = _spectrum.isActive();
        reply["ch_start"] = _spectrum.chStart();
        reply["ch_count"] = _spectrum.chCount();
        JsonObject pins = reply["pins"].to<JsonObject>();
        pins["sck"] = PIN_SPI_SCK;
        pins["miso"] = PIN_SPI_MISO;
        pins["mosi"] = PIN_SPI_MOSI;
        pins["csn"] = PIN_NRF24_CSN;
        pins["ce"] = PIN_NRF24_CE;
        return true;
    }

    if (strcmp(cmd, "NRF24_INIT") == 0) {
        ModuleManager::instance().prepareExclusive(this);
        const bool ok = Nrf24Radio::init();
        reply["ok"] = ok;
        reply["chip_connected"] = ok;
        if (!ok) reply["error"] = "nrf24_not_found";
        return true;
    }

    if (strcmp(cmd, "NRF24_DIAG") == 0) {
        if (!Nrf24Radio::isInitialized() && !Nrf24Radio::init()) {
            reply["ok"] = false;
            reply["error"] = "nrf24_not_found";
            return true;
        }
        RF24 *radio = Nrf24Radio::radio();
        SpiLockGuard guard;
        if (!guard.locked() || !radio) {
            reply["ok"] = false;
            reply["error"] = "spi_busy";
            return true;
        }
        SpiBus::selectNRF24();
        const bool connected = radio->isChipConnected();
        const bool pVariant = radio->isPVariant();
        SpiBus::deselectAll();
        reply["ok"] = connected;
        reply["chip_connected"] = connected;
        reply["is_p_variant"] = pVariant;
        return true;
    }

    if (strcmp(cmd, "NRF24_SPECTRUM_START") == 0 || strcmp(cmd, "NRF24_START") == 0) {
        ModuleManager::instance().prepareExclusive(this);
        stop();
        const bool ok = _spectrum.start(
            static_cast<uint8_t>(args["ch_start"] | 0U),
            static_cast<uint8_t>(args["ch_end"] | 125U),
            static_cast<uint16_t>(args["frame_ms"] | 80U),
            args["binary"] | true
        );
        reply["ok"] = ok;
        reply["streaming"] = ok;
        reply["ch_start"] = _spectrum.chStart();
        reply["ch_count"] = _spectrum.chCount();
        if (!ok) reply["error"] = "nrf24_not_found";
        return true;
    }

    if (strcmp(cmd, "NRF24_MONITOR_START") == 0) {
        ModuleManager::instance().prepareExclusive(this);
        stop();
        const bool ok = _monitor.start(
            static_cast<uint8_t>(args["channel"] | 76U),
            static_cast<uint16_t>(args["bucket_ms"] | 500U)
        );
        reply["ok"] = ok;
        if (!ok) reply["error"] = "nrf24_not_found";
        return true;
    }

    if (strcmp(cmd, "NRF24_SNIFF_START") == 0) {
        ModuleManager::instance().prepareExclusive(this);
        stop();
        const bool ok = _sniffer.start(
            static_cast<uint8_t>(args["channel"] | 76U),
            args["rate"] | "1m",
            args["addr"] | "E7E7E7E7E7",
            static_cast<uint8_t>(args["payload_size"] | 32U)
        );
        reply["ok"] = ok;
        if (!ok) reply["error"] = "nrf24_not_found";
        return true;
    }

    if (strcmp(cmd, "NRF24_JAM_DETECT_START") == 0) {
        ModuleManager::instance().prepareExclusive(this);
        stop();
        const bool ok = _jamDetect.start(static_cast<uint8_t>(args["threshold_pct"] | 45U));
        reply["ok"] = ok;
        if (!ok) reply["error"] = "nrf24_not_found";
        return true;
    }

    if (strcmp(cmd, "NRF24_STOP") == 0 || strcmp(cmd, "NRF24_MONITOR_STOP") == 0 ||
        strcmp(cmd, "NRF24_SNIFF_STOP") == 0 || strcmp(cmd, "NRF24_JAM_DETECT_STOP") == 0) {
        stop();
        reply["ok"] = true;
        reply["streaming"] = false;
        return true;
    }

    return false;
}

void Nrf24Module::tick() {
    _spectrum.tick();
    _monitor.tick();
    _sniffer.tick();
    _jamDetect.tick();
}
