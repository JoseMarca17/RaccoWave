#pragma once

#include <Arduino.h>

// Shared promiscuous mode controller for PCAP streaming & passive detectors.
class WifiPromiscuous {
public:
    enum class Mode : uint8_t {
        IDLE = 0,
        SNIFF_PCAP = 1,
        DEAUTH_DETECT = 2,
        CLIENT_DETECT = 3,
    };

    void start(Mode mode, uint8_t channel, bool hop);
    void stop();
    void tick();

    Mode mode() const { return _mode; }
    bool isActive() const { return _mode != Mode::IDLE; }
    uint8_t channel() const { return _channel; }
    bool hop() const { return _hop; }

    uint32_t deauthCount() const;
    uint32_t probeCount() const;
    uint32_t sniffFrames() const;

private:
    Mode _mode = Mode::IDLE;
    bool _hop = true;
    uint8_t _channel = 1;
    uint32_t _lastHopMs = 0;
    uint16_t _hopIntervalMs = 250;
};

