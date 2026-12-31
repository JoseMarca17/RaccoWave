#pragma once

#include "../../core/module.h"

// 2.4 GHz Wi-Fi analysis module (5 GHz / 6 GHz handled natively by Android).
// Phase 4 expands this with monitor/PCAP streaming (0x04) & passive detectors.
class WifiModule : public IModule {
public:
    const char *id() const override { return "wifi"; }
    const char *cmdPrefix() const override { return "WIFI_"; }
    void appendCapabilities(JsonArray &caps) const override;

    void stop() override;
    bool handleCommand(
        uint8_t frameId,
        const char *cmd,
        JsonObjectConst args,
        JsonDocument &reply
    ) override;
    void tick() override;
    bool isActive() const override { return _scanning; }

private:
    bool _scanning = false;
};
