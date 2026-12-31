#pragma once

#include <Arduino.h>

class Cc1101JamDetect {
public:
    bool start(float freqMhz, float thresholdDb);
    void stop();
    void tick();

    bool isActive() const { return _active; }

private:
    bool _active = false;
    float _freqMhz = 433.92f;
    float _baselineDbm = -95.0f;
    float _thresholdDb = 18.0f;
    uint8_t _streak = 0;
    uint32_t _lastTickMs = 0;
};

