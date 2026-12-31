#pragma once

#include <Arduino.h>

class Cc1101Spectrum {
public:
    bool start(float startMhz, float endMhz, uint8_t bins, uint16_t settleMs, uint16_t frameMs, bool binary);
    void stop();
    void tick();

    bool isActive() const { return _active; }
    float startMhz() const { return _startMhz; }
    float endMhz() const { return _endMhz; }
    uint8_t bins() const { return _bins; }
    uint16_t settleMs() const { return _settleMs; }

private:
    bool _active = false;
    bool _binary = true;
    float _startMhz = 433.0f;
    float _endMhz = 435.0f;
    uint8_t _bins = 64;
    uint16_t _settleMs = 3;
    uint16_t _frameIntervalMs = 150;
    uint16_t _seq = 0;
    uint32_t _lastTickMs = 0;
};

