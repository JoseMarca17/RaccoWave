#pragma once

#include "../../core/module.h"
#include "nrf24_jam_detect.h"
#include "nrf24_monitor.h"
#include "nrf24_sniffer.h"
#include "nrf24_spectrum.h"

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
    bool isActive() const override {
        return _spectrum.isActive() || _monitor.isActive() || _sniffer.isActive() || _jamDetect.isActive();
    }

private:
    Nrf24Spectrum _spectrum;
    Nrf24Monitor _monitor;
    Nrf24Sniffer _sniffer;
    Nrf24JamDetect _jamDetect;
};
