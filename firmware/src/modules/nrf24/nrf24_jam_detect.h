#pragma once

#include <Arduino.h>

class Nrf24JamDetect {
public:
    bool start(uint8_t thresholdPct);
    void stop();
    void tick();

    bool isActive() const { return _active; }

private:
    bool _active = false;
    uint8_t _thresholdPct = 45;
    uint8_t _streak = 0;
    uint32_t _lastTickMs = 0;
};

