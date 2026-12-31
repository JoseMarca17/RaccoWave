#pragma once

#include "../../core/module.h"
#include "cc1101_jam_detect.h"
#include "cc1101_raw.h"
#include "cc1101_spectrum.h"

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
        return _spectrum.isActive() || _raw.isRxActive() || _jamDetect.isActive();
    }

private:
    float _freqMhz = 433.92f;
    Cc1101Spectrum _spectrum;
    Cc1101Raw _raw;
    Cc1101JamDetect _jamDetect;
};
