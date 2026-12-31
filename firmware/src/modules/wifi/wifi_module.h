#pragma once

#include "../../core/module.h"

// 2.4 GHz Wi-Fi analysis & passive defense module (5/6 GHz handled by Android).
// Includes: AP Scan, Promiscuous PCAP streaming (BIN_STREAM 0x30),
//           passive Deauth/Disassoc Detector, and Client/Probe Detector.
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
    bool isActive() const override { return _mode != Mode::IDLE; }

private:
    enum class Mode : uint8_t {
        IDLE = 0,
        SCAN = 1,
        SNIFF = 2,
        DEAUTH_DETECT = 3,
        CLIENT_DETECT = 4,
    };

    void startPromiscuous(Mode m, uint8_t channel, bool hop);

    Mode _mode = Mode::IDLE;
    bool _hop = true;
    uint8_t _channel = 1;
    uint32_t _lastHopMs = 0;
    uint16_t _hopIntervalMs = 250;
};
