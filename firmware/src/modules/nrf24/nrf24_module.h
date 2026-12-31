#pragma once

#include "../../core/module.h"
#include <RF24.h>

// Adapted headless from Bruce:
//   firmware/src/modules/NRF24/nrf_common.cpp (safe CS/CE init)
//   firmware/src/modules/NRF24/nrf_spectrum.cpp (RPD sweep logic)
// Adds: Single-channel monitor buckets, passive packet sniffer, Jam Detector.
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
    bool isActive() const override { return _mode != Mode::IDLE; }

private:
    enum class Mode : uint8_t {
        IDLE = 0,
        SPECTRUM = 1,
        MONITOR = 2,
        SNIFF = 3,
        JAM_DETECT = 4,
    };

    bool initHardware();
    void sweepStep();
    void monitorTick();
    void sniffTick();
    void jamDetectTick();

    RF24 *_radio = nullptr;
    Mode _mode = Mode::IDLE;
    bool _initialized = false;
    bool _binaryStream = true;
    uint8_t _chStart = 0;
    uint8_t _chCount = 126;
    uint8_t _levels[126] = {0};
    uint16_t _seq = 0;
    uint32_t _lastTickMs = 0;
    uint16_t _frameIntervalMs = 80;

    // Single-channel monitor state
    uint8_t _monChannel = 76;
    uint16_t _monBucketMs = 500;
    uint32_t _monBucketStartMs = 0;
    uint32_t _monSamples = 0;
    uint32_t _monRpdHits = 0;
    uint32_t _monCarrierHits = 0;
    uint32_t _monBucketIdx = 0;

    // Passive sniffer state
    uint8_t _sniffPayloadSize = 32;
    uint32_t _pktCounter = 0;

    // Jam Detector state
    uint8_t _jamThresholdPct = 45;
    uint8_t _jamStreak = 0;
};
