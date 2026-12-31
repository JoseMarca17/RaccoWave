#include "nrf24_module.h"
#include "../../core/config_pins.h"
#include "../../core/module_mgr.h"
#include "../../core/protocol/frame_codec.h"
#include "../../core/protocol/protocol.h"
#include "../../core/spi_bus.h"

// Exact smoothing scale from Bruce firmware/src/modules/NRF24/nrf_spectrum.cpp
static constexpr uint8_t NRF_FULL_SCALE = 125;

static bool parseHexAddr5(const char *hex, uint8_t out[5]) {
    if (!hex || strlen(hex) < 10) return false;
    for (int i = 0; i < 5; ++i) {
        char pair[3] = {hex[i * 2], hex[i * 2 + 1], '\0'};
        char *end = nullptr;
        long val = strtol(pair, &end, 16);
        if (end != pair + 2) return false;
        out[i] = static_cast<uint8_t>(val);
    }
    return true;
}

void Nrf24Module::appendCapabilities(JsonArray &caps) const {
    caps.add("nrf24_spectrum");
    caps.add("nrf24_monitor");
    caps.add("nrf24_sniffer");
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
    _mode = Mode::IDLE;
    _jamStreak = 0;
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

    SpiBus::deselectAll();
    delay(5);

    if (!_radio) {
        _radio = new RF24(PIN_NRF24_CE, PIN_NRF24_CSN);
    }

    _initialized = _radio->begin(SpiBus::instance(), PIN_NRF24_CE, PIN_NRF24_CSN);
    if (_initialized) {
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
        reply["streaming"] = (_mode == Mode::SPECTRUM);
        reply["mode"] = static_cast<int>(_mode);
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
        stop();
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
        _mode = Mode::SPECTRUM;
        _lastTickMs = 0;
        reply["ok"] = true;
        reply["streaming"] = true;
        reply["ch_start"] = _chStart;
        reply["ch_count"] = _chCount;
        return true;
    }

    if (strcmp(cmd, "NRF24_MONITOR_START") == 0) {
        ModuleManager::instance().prepareExclusive(this);
        stop();
        _monChannel = static_cast<uint8_t>((args["channel"] | 76U) > 125 ? 125 : (args["channel"] | 76U));
        _monBucketMs = static_cast<uint16_t>(args["bucket_ms"] | 500U);
        if (!_initialized && !initHardware()) {
            reply["ok"] = false;
            reply["error"] = "nrf24_not_found";
            return true;
        }
        _monSamples = _monRpdHits = _monCarrierHits = _monBucketIdx = 0;
        _monBucketStartMs = millis();
        _mode = Mode::MONITOR;
        reply["ok"] = true;
        reply["channel"] = _monChannel;
        reply["bucket_ms"] = _monBucketMs;
        return true;
    }

    if (strcmp(cmd, "NRF24_SNIFF_START") == 0) {
        ModuleManager::instance().prepareExclusive(this);
        stop();
        const uint8_t ch = static_cast<uint8_t>((args["channel"] | 76U) > 125 ? 125 : (args["channel"] | 76U));
        const char *rate = args["rate"] | "1m";
        const char *addrHex = args["addr"] | "E7E7E7E7E7";
        const uint8_t pSize = static_cast<uint8_t>(args["payload_size"] | 32U);
        _sniffPayloadSize = (pSize >= 1 && pSize <= 32) ? pSize : 32;

        if (!_initialized && !initHardware()) {
            reply["ok"] = false;
            reply["error"] = "nrf24_not_found";
            return true;
        }

        uint8_t addr[5] = {0xE7, 0xE7, 0xE7, 0xE7, 0xE7};
        parseHexAddr5(addrHex, addr);

        SpiLockGuard guard;
        if (!guard.locked()) {
            reply["ok"] = false;
            reply["error"] = "spi_busy";
            return true;
        }
        SpiBus::selectNRF24();
        _radio->setAutoAck(false);
        _radio->disableCRC();
        _radio->setAddressWidth(5);
        _radio->setChannel(ch);
        if (strcasecmp(rate, "250k") == 0) _radio->setDataRate(RF24_250KBPS);
        else if (strcasecmp(rate, "2m") == 0) _radio->setDataRate(RF24_2MBPS);
        else _radio->setDataRate(RF24_1MBPS);
        _radio->setPayloadSize(_sniffPayloadSize);
        _radio->openReadingPipe(1, addr);
        _radio->startListening();
        SpiBus::deselectAll();

        _monChannel = ch;
        _pktCounter = 0;
        _mode = Mode::SNIFF;
        reply["ok"] = true;
        reply["channel"] = ch;
        reply["rate"] = rate;
        return true;
    }

    if (strcmp(cmd, "NRF24_JAM_DETECT_START") == 0) {
        ModuleManager::instance().prepareExclusive(this);
        stop();
        _jamThresholdPct = static_cast<uint8_t>(args["threshold_pct"] | 45U);
        if (!_initialized && !initHardware()) {
            reply["ok"] = false;
            reply["error"] = "nrf24_not_found";
            return true;
        }
        _jamStreak = 0;
        _mode = Mode::JAM_DETECT;
        _lastTickMs = 0;
        reply["ok"] = true;
        reply["threshold_pct"] = _jamThresholdPct;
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

void Nrf24Module::monitorTick() {
    SpiLockGuard guard(10);
    if (!guard.locked() || !_radio) return;

    SpiBus::selectNRF24();
    _radio->setChannel(_monChannel);
    _radio->startListening();
    delayMicroseconds(128);
    _radio->stopListening();
    const bool rpd = _radio->testRPD();
    const bool carrier = _radio->testCarrier();
    SpiBus::deselectAll();

    _monSamples++;
    if (rpd) _monRpdHits++;
    if (carrier) _monCarrierHits++;

    if (millis() - _monBucketStartMs >= _monBucketMs) {
        JsonDocument ev;
        ev["ev"] = "nrf24_monitor";
        ev["channel"] = _monChannel;
        ev["bucket"] = _monBucketIdx++;
        ev["bucket_ms"] = _monBucketMs;
        ev["samples"] = _monSamples;
        ev["rpd_hits"] = _monRpdHits;
        ev["carrier_hits"] = _monCarrierHits;
        ev["rpd_pct"] = _monSamples > 0 ? (100.0 * _monRpdHits / _monSamples) : 0.0;
        RwProtocol::emitEvent(ev);

        _monSamples = _monRpdHits = _monCarrierHits = 0;
        _monBucketStartMs = millis();
    }
}

void Nrf24Module::sniffTick() {
    SpiLockGuard guard(10);
    if (!guard.locked() || !_radio) return;

    uint8_t buf[32] = {0};
    uint8_t pipe = 0;
    bool got = false;
    bool rpd = false;

    SpiBus::selectNRF24();
    if (_radio->available(&pipe)) {
        _radio->read(buf, _sniffPayloadSize);
        rpd = _radio->testRPD();
        got = true;
    }
    SpiBus::deselectAll();

    if (!got) return;
    char hexBuf[65];
    for (uint8_t i = 0; i < _sniffPayloadSize; ++i) {
        snprintf(hexBuf + i * 2, 3, "%02X", buf[i]);
    }
    hexBuf[_sniffPayloadSize * 2] = '\0';

    JsonDocument ev;
    ev["ev"] = "nrf24_pkt";
    ev["counter"] = ++_pktCounter;
    ev["channel"] = _monChannel;
    ev["pipe"] = pipe;
    ev["len"] = _sniffPayloadSize;
    ev["rpd"] = rpd;
    ev["hex"] = hexBuf;
    RwProtocol::emitEvent(ev);
}

void Nrf24Module::jamDetectTick() {
    if (millis() - _lastTickMs < 250) return;
    _lastTickMs = millis();

    SpiLockGuard guard(20);
    if (!guard.locked() || !_radio) return;

    uint8_t hits = 0;
    SpiBus::selectNRF24();
    for (uint8_t ch = 0; ch < 80; ++ch) {
        _radio->setChannel(ch);
        _radio->startListening();
        delayMicroseconds(128);
        _radio->stopListening();
        if (_radio->testRPD()) hits++;
    }
    SpiBus::deselectAll();

    const uint8_t pct = static_cast<uint8_t>((hits * 100U) / 80U);
    if (pct >= _jamThresholdPct) {
        _jamStreak++;
        if (_jamStreak >= 3) {
            JsonDocument ev;
            ev["ev"] = "nrf24_jam_alert";
            ev["rpd_pct"] = pct;
            ev["hits"] = hits;
            RwProtocol::emitEvent(ev);
            _jamStreak = 0;
        }
    } else {
        _jamStreak = 0;
    }
}

void Nrf24Module::tick() {
    if (!_initialized) return;
    switch (_mode) {
        case Mode::SPECTRUM:
            if (millis() - _lastTickMs >= _frameIntervalMs) {
                _lastTickMs = millis();
                sweepStep();
            }
            break;
        case Mode::MONITOR:
            monitorTick();
            break;
        case Mode::SNIFF:
            sniffTick();
            break;
        case Mode::JAM_DETECT:
            jamDetectTick();
            break;
        default:
            break;
    }
}
