#include "nrf24_module.h"
#include "../../core/config_pins.h"
#include "../../core/module_mgr.h"
#include "../../core/protocol/frame_codec.h"
#include "../../core/protocol/protocol.h"
#include "../../core/spi_bus.h"

// Exact smoothing scale from Bruce firmware/src/modules/NRF24/nrf_spectrum.cpp
static constexpr uint8_t NRF_FULL_SCALE = 125;

void Nrf24Module::appendCapabilities(JsonArray &caps) const {
    caps.add("nrf24_spectrum");
    caps.add("nrf24_diag");
    caps.add("nrf24_jam_detect");
}

void Nrf24Module::setup() {
    pinMode(PIN_NRF24_CSN, OUTPUT);
    digitalWrite(PIN_NRF24_CSN, HIGH);
    pinMode(PIN_NRF24_CE, OUTPUT);
    digitalWrite(PIN_NRF24_CE, LOW);
}

void Nrf24Module::stop() {
    _streaming = false;
    if (_initialized && _radio) {
        SpiLockGuard guard;
        if (guard.locked()) {
            SpiBus::selectNRF24();
            _radio->stopListening();
            SpiBus::deselectAll();
        }
    }
    digitalWrite(PIN_NRF24_CE, LOW);
}

// Safe init sequence adapted from Bruce firmware/src/modules/NRF24/nrf_common.cpp
bool Nrf24Module::initHardware() {
    SpiLockGuard guard;
    if (!guard.locked()) return false;

    // Re-assert CE LOW and CS HIGH before begin()
    SpiBus::deselectAll();
    delay(5);

    if (!_radio) {
        _radio = new RF24(PIN_NRF24_CE, PIN_NRF24_CSN);
    }

    _initialized = _radio->begin(SpiBus::instance(), PIN_NRF24_CE, PIN_NRF24_CSN);
    if (_initialized) {
        // Exact passive RPD sweep configuration from Bruce nrf_spectrum.cpp
        _radio->setAutoAck(false);
        _radio->disableCRC();
        _radio->setAddressWidth(2);
        const uint8_t noiseAddr[][2] = {
            {0x55, 0x55}, {0xAA, 0xAA}, {0xA0, 0xAA},
            {0xAB, 0xAA}, {0xAC, 0xAA}, {0xAD, 0xAA},
        };
        for (uint8_t i = 0; i < 6; ++i) {
            _radio->openReadingPipe(i, noiseAddr[i]);
        }
        _radio->setDataRate(RF24_1MBPS);
        _radio->stopListening();
    }
    SpiBus::deselectAll();
    return _initialized;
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
        reply["initialized"] = _initialized;
        reply["streaming"] = _streaming;
        reply["ch_start"] = _chStart;
        reply["ch_count"] = _chCount;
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
        const bool ok = initHardware();
        reply["ok"] = ok;
        reply["chip_connected"] = ok;
        if (!ok) reply["error"] = "nrf24_not_found";
        return true;
    }

    if (strcmp(cmd, "NRF24_DIAG") == 0) {
        if (!_initialized && !initHardware()) {
            reply["ok"] = false;
            reply["error"] = "nrf24_not_found";
            return true;
        }
        SpiLockGuard guard;
        if (!guard.locked()) {
            reply["ok"] = false;
            reply["error"] = "spi_busy";
            return true;
        }
        SpiBus::selectNRF24();
        const bool connected = _radio->isChipConnected();
        const bool pVariant = _radio->isPVariant();
        SpiBus::deselectAll();
        reply["ok"] = connected;
        reply["chip_connected"] = connected;
        reply["is_p_variant"] = pVariant;
        return true;
    }

    if (strcmp(cmd, "NRF24_SPECTRUM_START") == 0 || strcmp(cmd, "NRF24_START") == 0) {
        ModuleManager::instance().prepareExclusive(this);
        uint32_t chStart = args["ch_start"] | 0U;
        uint32_t chEnd = args["ch_end"] | 125U;
        if (chStart > 125) chStart = 125;
        if (chEnd > 125) chEnd = 125;
        if (chEnd < chStart) {
            uint32_t t = chStart;
            chStart = chEnd;
            chEnd = t;
        }
        _chStart = static_cast<uint8_t>(chStart);
        _chCount = static_cast<uint8_t>(chEnd - chStart + 1);
        _frameIntervalMs = static_cast<uint16_t>(args["frame_ms"] | 80U);
        _binaryStream = args["binary"] | true;

        if (!_initialized && !initHardware()) {
            reply["ok"] = false;
            reply["error"] = "nrf24_not_found";
            return true;
        }
        memset(_levels, 0, sizeof(_levels));
        _streaming = true;
        _lastFrameMs = 0;
        reply["ok"] = true;
        reply["streaming"] = true;
        reply["ch_start"] = _chStart;
        reply["ch_count"] = _chCount;
        return true;
    }

    if (strcmp(cmd, "NRF24_STOP") == 0) {
        stop();
        reply["ok"] = true;
        reply["streaming"] = false;
        return true;
    }

    return false;
}

void Nrf24Module::sweepStep() {
    SpiLockGuard guard(20);
    if (!guard.locked() || !_radio) return;

    uint8_t activeChannels = 0;
    uint8_t peakCh = _chStart;
    uint8_t peakVal = 0;

    SpiBus::selectNRF24();
    digitalWrite(PIN_NRF24_CE, LOW);
    for (uint8_t i = 0; i < _chCount; ++i) {
        const uint8_t ch = _chStart + i;
        _radio->setChannel(ch);
        _radio->startListening();
        delayMicroseconds(128);
        _radio->stopListening();

        const int rpd = _radio->testRPD() ? 1 : 0;
        // Exact Bruce exponential smoothing toward NRF_FULL_SCALE (125)
        _levels[i] = static_cast<uint8_t>((_levels[i] * 3 + rpd * NRF_FULL_SCALE) / 4);
        if (_levels[i] > 0) activeChannels++;
        if (_levels[i] > peakVal) {
            peakVal = _levels[i];
            peakCh = ch;
        }
    }
    SpiBus::deselectAll();

    const uint16_t seq = _seq++;
    if (_binaryStream) {
        // [sub=0x20:1B][seq:2B LE][ch_start:1B][ch_count:1B][levels_u8[ch_count]]
        uint8_t pkt[5 + 126];
        pkt[0] = static_cast<uint8_t>(RwFrame::StreamSubType::NRF24_SPECTRUM);
        pkt[1] = static_cast<uint8_t>(seq & 0xFF);
        pkt[2] = static_cast<uint8_t>((seq >> 8) & 0xFF);
        pkt[3] = _chStart;
        pkt[4] = _chCount;
        memcpy(pkt + 5, _levels, _chCount);
        RwFrame::send(RwFrame::Type::BIN_STREAM, static_cast<uint8_t>(seq & 0xFF), pkt, 5 + _chCount);
    } else {
        JsonDocument ev;
        ev["ev"] = "nrf24_spec";
        ev["seq"] = seq;
        ev["active_channels"] = activeChannels;
        ev["peak_channel"] = peakCh;
        JsonArray arr = ev["levels"].to<JsonArray>();
        for (uint8_t i = 0; i < _chCount; ++i) arr.add(_levels[i]);
        RwProtocol::emitEvent(ev);
    }
}

void Nrf24Module::tick() {
    if (!_streaming || !_initialized) return;
    if (millis() - _lastFrameMs < _frameIntervalMs) return;
    _lastFrameMs = millis();
    sweepStep();
}
