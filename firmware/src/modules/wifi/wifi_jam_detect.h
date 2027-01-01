#pragma once

#include <Arduino.h>

// Headless passive deauth/disassoc rate detector (inspired by Bruce jam_detect.h).
class WifiJamDetect {
public:
    void start(uint8_t channel, bool hop, uint16_t thresholdPerSec);
    void stop();
    void tick();
    bool isActive() const { return _active; }

private:
    bool _active = false;
    bool _hop = true;
    uint8_t _channel = 1;
    uint16_t _thresholdPerSec = 5;
    uint32_t _lastHopMs = 0;
    uint32_t _windowStartMs = 0;
};

