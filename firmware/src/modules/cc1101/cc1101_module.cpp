#include "cc1101_module.h"
#include "rf_freq_table.h"
#include "../../core/config_pins.h"
#include "../../core/module_mgr.h"
#include "../../core/protocol/frame_codec.h"
#include "../../core/protocol/protocol.h"
#include "../../core/spi_bus.h"
#include <ELECHOUSE_CC1101_SRC_DRV.h>

// ISR ring buffer for GDO0 OOK/ASK raw edge timing capture
namespace {
static constexpr size_t RAW_MAX_PULSES = 256;
volatile int32_t s_rawPulses[RAW_MAX_PULSES];
volatile size_t s_rawCount = 0;
volatile uint32_t s_lastEdgeUs = 0;
volatile bool s_rawArmed = false;

void IRAM_ATTR onGdo0Change() {
    if (!s_rawArmed) return;
    const uint32_t now = micros();
    const uint32_t dur = now - s_lastEdgeUs;
    s_lastEdgeUs = now;
    if (dur < 50 || dur > 50000) return;
    const size_t idx = s_rawCount;
    if (idx < RAW_MAX_PULSES) {
        // Positive = mark (previous state HIGH), negative = space (previous state LOW)
        const int level = digitalRead(PIN_CC1101_GDO0);
        s_rawPulses[idx] = level ? -static_cast<int32_t>(dur) : static_cast<int32_t>(dur);
        s_rawCount = idx + 1;
    }
}
} // namespace

// Exact interpolation helper from Bruce firmware/src/modules/rf/rf_utils.cpp
static uint8_t cc1101InterpolateFsctrl0(
    float frequency,
    float minFreq,
    float maxFreq,
    uint8_t minValue,
    uint8_t maxValue
) {
    if (frequency <= minFreq) return minValue;
    if (frequency >= maxFreq) return maxValue;
    const float ratio = (frequency - minFreq) / (maxFreq - minFreq);
    return static_cast<uint8_t>(minValue + (ratio * static_cast<float>(maxValue - minValue)) + 0.5f);
}

void Cc1101Module::appendCapabilities(JsonArray &caps) const {
    caps.add("cc1101_spectrum");
    caps.add("cc1101_diag");
    caps.add("cc1101_freqs");
    caps.add("cc1101_raw_rx");
    caps.add("cc1101_raw_tx");
    caps.add("cc1101_jam_detect");
}

void Cc1101Module::setup() {
    pinMode(PIN_CC1101_GDO0, INPUT);
}

void Cc1101Module::stop() {
    if (_mode == Mode::RAW_RX) {
        s_rawArmed = false;
        detachInterrupt(digitalPinToInterrupt(PIN_CC1101_GDO0));
    }
    _mode = Mode::IDLE;
    _jamHitStreak = 0;
    if (_initialized) {
        SpiLockGuard guard;
        if (guard.locked()) {
            SpiBus::selectCC1101();
            ELECHOUSE_cc1101.setSidle();
            SpiBus::deselectAll();
        }
    }
}

void Cc1101Module::waitForIdle() {
    const uint32_t start = millis();
    while ((ELECHOUSE_cc1101.SpiReadStatus(CC1101_MARCSTATE) & 0x1F) != 0x01) {
        if (millis() - start > 20) break;
        delay(1);
    }
}

// Exact calibration logic from Bruce firmware/src/modules/rf/rf_utils.cpp
void Cc1101Module::applyPreciseCalibration(float frequency, bool isTx) {
    uint8_t fsctrl0 = 0x00;
    uint8_t test0 = 0x09;
    bool highVco = true;

    if (frequency >= 280.0f && frequency <= 348.0f) {
        fsctrl0 = cc1101InterpolateFsctrl0(frequency, 280.0f, 348.0f, 24, 28);
        highVco = frequency >= 322.88f;
    } else if (frequency >= 387.0f && frequency <= 464.0f) {
        fsctrl0 = cc1101InterpolateFsctrl0(frequency, 387.0f, 464.0f, 31, 38);
        highVco = frequency >= 430.50f;
    } else if (frequency >= 779.0f && frequency <= 899.99f) {
        fsctrl0 = cc1101InterpolateFsctrl0(frequency, 779.0f, 899.99f, 65, 76);
        highVco = frequency >= 861.0f;
    } else if (frequency >= 900.0f && frequency <= 928.0f) {
        fsctrl0 = cc1101InterpolateFsctrl0(frequency, 900.0f, 928.0f, 77, 79);
        highVco = true;
    } else {
        return;
    }

    test0 = highVco ? 0x09 : 0x0B;

    ELECHOUSE_cc1101.SpiWriteReg(CC1101_FSCTRL0, fsctrl0);
    ELECHOUSE_cc1101.SpiWriteReg(CC1101_TEST0, test0);
    if (isTx) {
        ELECHOUSE_cc1101.SpiWriteReg(CC1101_FREND0, 0x11);
        ELECHOUSE_cc1101.setPA(12);
    } else {
        ELECHOUSE_cc1101.SpiWriteReg(CC1101_FREND1, 0xB6);
    }
    ELECHOUSE_cc1101.SpiStrobe(CC1101_SCAL);
    waitForIdle();

    if (highVco) {
        const uint8_t fscal2 = ELECHOUSE_cc1101.SpiReadReg(CC1101_FSCAL2);
        if (fscal2 < 0x20) {
            ELECHOUSE_cc1101.SpiWriteReg(CC1101_FSCAL2, fscal2 + 0x20);
            ELECHOUSE_cc1101.SpiStrobe(CC1101_SCAL);
            waitForIdle();
        }
    }
}

// Exact OOK preset from Bruce firmware/src/modules/rf/rf_utils.cpp
void Cc1101Module::applyFixedFreqOokPreset(bool isTx) {
    ELECHOUSE_cc1101.SpiWriteReg(CC1101_FSCTRL1, 0x06);
    ELECHOUSE_cc1101.SpiWriteReg(CC1101_MDMCFG0, 0x00);
    ELECHOUSE_cc1101.SpiWriteReg(CC1101_MDMCFG1, 0x00);
    ELECHOUSE_cc1101.SpiWriteReg(CC1101_MDMCFG2, 0x30);
    ELECHOUSE_cc1101.SpiWriteReg(CC1101_MDMCFG3, 0x32);
    ELECHOUSE_cc1101.SpiWriteReg(CC1101_MDMCFG4, 0x67);
    ELECHOUSE_cc1101.SpiWriteReg(CC1101_MCSM0, 0x18);
    ELECHOUSE_cc1101.SpiWriteReg(CC1101_FOCCFG, 0x18);
    ELECHOUSE_cc1101.SpiWriteReg(CC1101_FREND0, 0x11);
    if (isTx) {
        ELECHOUSE_cc1101.SpiWriteReg(CC1101_FIFOTHR, 0x47);
        ELECHOUSE_cc1101.setPA(12);
    } else {
        ELECHOUSE_cc1101.SpiWriteReg(CC1101_FIFOTHR, 0x07);
        ELECHOUSE_cc1101.SpiWriteReg(CC1101_AGCCTRL0, 0x40);
        ELECHOUSE_cc1101.SpiWriteReg(CC1101_AGCCTRL1, 0x01);
        ELECHOUSE_cc1101.SpiWriteReg(CC1101_AGCCTRL2, 0xC7);
        ELECHOUSE_cc1101.SpiWriteReg(CC1101_FREND1, 0xB6);
    }
}

bool Cc1101Module::initHardware(float freqMhz, bool isTx) {
    SpiLockGuard guard;
    if (!guard.locked()) return false;

    SpiBus::selectCC1101();
    ELECHOUSE_cc1101.setSpiPin(PIN_SPI_SCK, PIN_SPI_MISO, PIN_SPI_MOSI, PIN_CC1101_CSN);
    ELECHOUSE_cc1101.setGDO0(PIN_CC1101_GDO0);
    ELECHOUSE_cc1101.Init();
    _version = ELECHOUSE_cc1101.SpiReadStatus(CC1101_VERSION);
    _initialized = (_version != 0x00 && _version != 0xFF);
    if (_initialized) {
        ELECHOUSE_cc1101.setMHZ(freqMhz);
        applyPreciseCalibration(freqMhz, isTx);
        ELECHOUSE_cc1101.setRxBW(200);
        if (!isTx) ELECHOUSE_cc1101.SetRx();
    }
    SpiBus::deselectAll();
    return _initialized;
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
        reply["initialized"] = _initialized;
        reply["streaming"] = (_mode == Mode::SPECTRUM);
        reply["mode"] = static_cast<int>(_mode);
        reply["version"] = _version;
        reply["freq_mhz"] = _freqMhz;
        reply["start_mhz"] = _startMhz;
        reply["end_mhz"] = _endMhz;
        reply["bins"] = _bins;
        reply["settle_ms"] = _settleMs;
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
        for (size_t i = 0; i < sizeof(SUBGHZ_FREQUENCY_LIST) / sizeof(SUBGHZ_FREQUENCY_LIST[0]); ++i) {
            freqs.add(SUBGHZ_FREQUENCY_LIST[i]);
        }
        return true;
    }

    if (strcmp(cmd, "CC1101_INIT") == 0) {
        ModuleManager::instance().prepareExclusive(this);
        _freqMhz = args["freq_mhz"] | _freqMhz;
        const bool ok = initHardware(_freqMhz, false);
        reply["ok"] = ok;
        reply["version"] = _version;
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
        _startMhz = args["start_mhz"] | _startMhz;
        _endMhz = args["end_mhz"] | _endMhz;
        if (_endMhz < _startMhz) {
            float tmp = _startMhz;
            _startMhz = _endMhz;
            _endMhz = tmp;
        }
        uint32_t reqBins = args["bins"] | 64U;
        if (reqBins < 8) reqBins = 8;
        if (reqBins > 128) reqBins = 128;
        _bins = static_cast<uint8_t>(reqBins);
        _settleMs = static_cast<uint16_t>(args["settle_ms"] | 3U);
        _frameIntervalMs = static_cast<uint16_t>(args["frame_ms"] | 150U);
        _binaryStream = args["binary"] | true;

        if (!_initialized && !initHardware(_startMhz, false)) {
            reply["ok"] = false;
            reply["error"] = "cc1101_not_found";
            return true;
        }
        _mode = Mode::SPECTRUM;
        _lastTickMs = 0;
        reply["ok"] = true;
        reply["streaming"] = true;
        reply["bins"] = _bins;
        return true;
    }

    if (strcmp(cmd, "CC1101_RAW_RX_START") == 0) {
        ModuleManager::instance().prepareExclusive(this);
        stop();
        _freqMhz = args["freq_mhz"] | _freqMhz;
        if (!initHardware(_freqMhz, false)) {
            reply["ok"] = false;
            reply["error"] = "cc1101_not_found";
            return true;
        }
        SpiLockGuard guard;
        if (!guard.locked()) {
            reply["ok"] = false;
            reply["error"] = "spi_busy";
            return true;
        }
        SpiBus::selectCC1101();
        applyFixedFreqOokPreset(false);
        ELECHOUSE_cc1101.SetRx();
        SpiBus::deselectAll();

        pinMode(PIN_CC1101_GDO0, INPUT);
        s_rawCount = 0;
        s_lastEdgeUs = micros();
        s_rawArmed = true;
        attachInterrupt(digitalPinToInterrupt(PIN_CC1101_GDO0), onGdo0Change, CHANGE);

        _mode = Mode::RAW_RX;
        _lastTickMs = millis();
        reply["ok"] = true;
        reply["freq_mhz"] = _freqMhz;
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
        if (!initHardware(_freqMhz, true)) {
            reply["ok"] = false;
            reply["error"] = "cc1101_not_found";
            return true;
        }
        SpiLockGuard guard;
        if (!guard.locked()) {
            reply["ok"] = false;
            reply["error"] = "spi_busy";
            return true;
        }
        SpiBus::selectCC1101();
        applyFixedFreqOokPreset(true);
        ELECHOUSE_cc1101.SetTx();
        pinMode(PIN_CC1101_GDO0, OUTPUT);
        digitalWrite(PIN_CC1101_GDO0, LOW);

        const uint8_t repeats = static_cast<uint8_t>(args["repeat"] | 1U);
        const size_t n = timings.size();
        for (uint8_t r = 0; r < (repeats > 5 ? 5 : repeats); ++r) {
            for (size_t i = 0; i < n; ++i) {
                const int32_t t = timings[i].as<int32_t>();
                const uint32_t dur = static_cast<uint32_t>(t < 0 ? -t : t);
                digitalWrite(PIN_CC1101_GDO0, t >= 0 ? HIGH : LOW);
                delayMicroseconds(dur > 50000 ? 50000 : dur);
            }
            digitalWrite(PIN_CC1101_GDO0, LOW);
        }
        pinMode(PIN_CC1101_GDO0, INPUT);
        ELECHOUSE_cc1101.setSidle();
        SpiBus::deselectAll();

        reply["ok"] = true;
        reply["sent"] = n;
        reply["freq_mhz"] = _freqMhz;
        return true;
    }

    if (strcmp(cmd, "CC1101_JAM_DETECT_START") == 0) {
        ModuleManager::instance().prepareExclusive(this);
        stop();
        _freqMhz = args["freq_mhz"] | _freqMhz;
        _jamThresholdDb = args["threshold_db"] | 18.0f;
        if (!initHardware(_freqMhz, false)) {
            reply["ok"] = false;
            reply["error"] = "cc1101_not_found";
            return true;
        }
        _baselineDbm = -95.0f;
        _jamHitStreak = 0;
        _mode = Mode::JAM_DETECT;
        _lastTickMs = 0;
        reply["ok"] = true;
        reply["freq_mhz"] = _freqMhz;
        reply["threshold_db"] = _jamThresholdDb;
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

void Cc1101Module::sweepStep() {
    SpiLockGuard guard(20);
    if (!guard.locked()) return;

    int8_t rssiBuf[128];
    int peakRssi = -128;
    uint8_t peakBin = 0;
    int32_t rssiSum = 0;

    const float span = _endMhz - _startMhz;
    const float stepMhz = (_bins > 1) ? (span / static_cast<float>(_bins - 1)) : 0.0f;

    SpiBus::selectCC1101();
    ELECHOUSE_cc1101.setRxBW(200);
    ELECHOUSE_cc1101.SetRx();

    for (uint8_t b = 0; b < _bins; ++b) {
        const float f = _startMhz + stepMhz * static_cast<float>(b);
        ELECHOUSE_cc1101.setMHZ(f);
        delay(_settleMs);
        int rssi = ELECHOUSE_cc1101.getRssi();
        if (rssi < -128) rssi = -128;
        if (rssi > 0) rssi = 0;
        rssiBuf[b] = static_cast<int8_t>(rssi);
        rssiSum += rssi;
        if (rssi > peakRssi) {
            peakRssi = rssi;
            peakBin = b;
        }
    }
    SpiBus::deselectAll();

    const uint16_t seq = _seq++;
    if (_binaryStream) {
        uint8_t pkt[12 + 128];
        const uint32_t startKhz = static_cast<uint32_t>(_startMhz * 1000.0f);
        const uint32_t stepKhz = static_cast<uint32_t>(stepMhz * 1000.0f);
        pkt[0] = static_cast<uint8_t>(RwFrame::StreamSubType::CC1101_SPECTRUM);
        pkt[1] = static_cast<uint8_t>(seq & 0xFF);
        pkt[2] = static_cast<uint8_t>((seq >> 8) & 0xFF);
        memcpy(pkt + 3, &startKhz, 4);
        memcpy(pkt + 7, &stepKhz, 4);
        pkt[11] = _bins;
        memcpy(pkt + 12, rssiBuf, _bins);
        RwFrame::send(RwFrame::Type::BIN_STREAM, static_cast<uint8_t>(seq & 0xFF), pkt, 12 + _bins);
    } else {
        JsonDocument ev;
        ev["ev"] = "cc1101_spec";
        ev["seq"] = seq;
        ev["start_mhz"] = _startMhz;
        ev["end_mhz"] = _endMhz;
        ev["peak_bin"] = peakBin;
        ev["peak_freq_mhz"] = _startMhz + stepMhz * peakBin;
        ev["peak_rssi_dbm"] = peakRssi;
        ev["noise_floor_dbm"] = rssiSum / _bins;
        JsonArray arr = ev["rssi_dbm"].to<JsonArray>();
        for (uint8_t b = 0; b < _bins; ++b) arr.add(rssiBuf[b]);
        RwProtocol::emitEvent(ev);
    }
}

void Cc1101Module::rawRxTick() {
    if (millis() - _lastTickMs < 200) return;
    _lastTickMs = millis();

    const size_t count = s_rawCount;
    if (count < 16) return;

    s_rawArmed = false;
    const size_t sendCount = count > RAW_MAX_PULSES ? RAW_MAX_PULSES : count;
    JsonDocument ev;
    ev["ev"] = "cc1101_raw";
    ev["freq_mhz"] = _freqMhz;
    ev["count"] = sendCount;
    JsonArray arr = ev["timings"].to<JsonArray>();
    for (size_t i = 0; i < sendCount; ++i) {
        arr.add(s_rawPulses[i]);
    }
    s_rawCount = 0;
    s_lastEdgeUs = micros();
    s_rawArmed = true;

    RwProtocol::emitEvent(ev);
}

void Cc1101Module::jamDetectTick() {
    if (millis() - _lastTickMs < 250) return;
    _lastTickMs = millis();

    SpiLockGuard guard(20);
    if (!guard.locked()) return;

    SpiBus::selectCC1101();
    const int rssi = ELECHOUSE_cc1101.getRssi();
    SpiBus::deselectAll();

    const float delta = static_cast<float>(rssi) - _baselineDbm;
    if (delta >= _jamThresholdDb) {
        _jamHitStreak++;
        if (_jamHitStreak >= 3) {
            JsonDocument ev;
            ev["ev"] = "cc1101_jam_alert";
            ev["freq_mhz"] = _freqMhz;
            ev["rssi_dbm"] = rssi;
            ev["baseline_dbm"] = _baselineDbm;
            ev["delta_db"] = delta;
            RwProtocol::emitEvent(ev);
            _jamHitStreak = 0;
        }
    } else {
        _jamHitStreak = 0;
        _baselineDbm = _baselineDbm * 0.9f + static_cast<float>(rssi) * 0.1f;
    }
}

void Cc1101Module::tick() {
    if (!_initialized) return;
    switch (_mode) {
        case Mode::SPECTRUM:
            if (millis() - _lastTickMs >= _frameIntervalMs) {
                _lastTickMs = millis();
                sweepStep();
            }
            break;
        case Mode::RAW_RX:
            rawRxTick();
            break;
        case Mode::JAM_DETECT:
            jamDetectTick();
            break;
        default:
            break;
    }
}
