#pragma once

#include <Arduino.h>

class Nrf24Spectrum {
public:
    bool start(uint8_t chStart, uint8_t chEnd, uint16_t frameMs, bool binary);
    void stop();
    void tick();

    bool isActive() const { return _active; }
    uint8_t chStart() const { return _chStart; }
    uint8_t chCount() const { return _chCount; }

private:
    bool _active = false;
    bool _binary = true;
    uint8_t _chStart = 0;
    uint8_t _chCount = 126;
    uint8_t _levels[126] = {0};
    uint16_t _seq = 0;
    uint16_t _frameIntervalMs = 80;
    uint32_t _lastTickMs = 0;
};

