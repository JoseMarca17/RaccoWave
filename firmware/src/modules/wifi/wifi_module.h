#pragma once

#include "../../core/module.h"
#include "wifi_channel_analyzer.h"
#include "wifi_jam_detect.h"
#include "wifi_promiscuous.h"
#include "wifi_scan.h"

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
    bool isActive() const override {
        return _scan.isActive() || _promisc.isActive() ||
               _analyzer.isActive() || _jamDetect.isActive();
    }

private:
    WifiScan _scan;
    WifiPromiscuous _promisc;
    WifiChannelAnalyzer _analyzer;
    WifiJamDetect _jamDetect;
};
