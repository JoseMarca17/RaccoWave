#pragma once

#include "../../core/module.h"

// Adapted headless from Bruce:
//   firmware/src/modules/rf/rf_utils.cpp (calibration & OOK preset)
//   firmware/src/modules/rf/rf_waterfall.cpp (RSSI sweep in bins)
//   firmware/src/modules/rf/record.cpp / emit.cpp (OOK raw timing capture/replay)
// Note: No active jamming; provides passive Jam Detector (noise-floor anomaly).
class Cc1101Module : public IModule {
public:
    const char *id() const override { return "cc1101"; }
    const char *cmdPrefix() const override { return "CC1101_"; }
    void appendCapabilities(JsonArray &caps) const override;

    void setup() override;
    void stop() override;
    bool handleCommand(
        uint8_t frameId,
        const char *cmd,
        JsonObjectConst args,
        JsonDocument &reply
    ) override;
    void tick() override;
    bool isActive() const override {
        return _mode != Mode::IDLE;
    }

private:
    enum class Mode : uint8_t {
        IDLE = 0,
        SPECTRUM = 1,
        RAW_RX = 2,
        JAM_DETECT = 3,
    };

    bool initHardware(float freqMhz, bool isTx = false);
    void applyPreciseCalibration(float frequency, bool isTx);
    void applyFixedFreqOokPreset(bool isTx);
    void waitForIdle();
    void sweepStep();
    void rawRxTick();
    void jamDetectTick();

    Mode _mode = Mode::IDLE;
    bool _initialized = false;
    bool _binaryStream = true;
    uint8_t _version = 0;

    float _startMhz = 433.0f;
    float _endMhz = 435.0f;
    float _freqMhz = 433.92f;
    uint8_t _bins = 64;
    uint16_t _settleMs = 3;
    uint16_t _seq = 0;
    uint32_t _lastTickMs = 0;
    uint16_t _frameIntervalMs = 150;

    // Jam Detector state (noise-floor EMA anomaly detection)
    float _baselineDbm = -95.0f;
    float _jamThresholdDb = 18.0f;
    uint8_t _jamHitStreak = 0;
};
