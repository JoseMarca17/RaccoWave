#pragma once

#include "../../core/module.h"
#include <RF24.h>

// Adapted headless from Bruce:
//   firmware/src/modules/NRF24/nrf_common.cpp (safe CS/CE init)
//   firmware/src/modules/NRF24/nrf_spectrum.cpp (RPD sweep logic)
// Note: No active jamming; provides Jam Detector (noise/RPD density) only.
class Nrf24Module : public IModule {
public:
    const char *id() const override { return "nrf24"; }
    const char *cmdPrefix() const override { return "NRF24_"; }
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
    void sweepStep();

    RF24 *_radio = nullptr;
    bool _initialized = false;
    bool _streaming = false;
    bool _binaryStream = true;
    uint8_t _chStart = 0;
    uint8_t _chCount = 126;
    uint8_t _levels[126] = {0};
    uint16_t _seq = 0;
    uint32_t _lastFrameMs = 0;
    uint16_t _frameIntervalMs = 80;
};
