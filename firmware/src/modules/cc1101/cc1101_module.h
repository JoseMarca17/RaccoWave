#pragma once

#include "../../core/module.h"

// Adapted headless from Bruce:
//   firmware/src/modules/rf/rf_utils.cpp (calibration & OOK preset)
//   firmware/src/modules/rf/rf_waterfall.cpp (RSSI sweep in bins)
// Note: No active jamming; provides Jam Detector (noise-floor anomaly) only.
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
    bool isActive() const override { return _streaming; }

private:
    bool initHardware();
    void applyPreciseCalibration(float frequency, bool isTx);
    void applyFixedFreqOokPreset(bool isTx);
    void waitForIdle();
    void sweepStep();

    bool _initialized = false;
    bool _streaming = false;
    bool _binaryStream = true;
    uint8_t _version = 0;

    float _startMhz = 433.0f;
    float _endMhz = 435.0f;
    uint8_t _bins = 64;
    uint16_t _settleMs = 3;
    uint16_t _seq = 0;
    uint32_t _lastFrameMs = 0;
    uint16_t _frameIntervalMs = 150;
};
