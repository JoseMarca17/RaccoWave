#pragma once

#include <Arduino.h>

class Nrf24Monitor {
public:
    bool start(uint8_t channel, uint16_t bucketMs);
    void stop();
    void tick();

    bool isActive() const { return _active; }

private:
    bool _active = false;
    uint8_t _channel = 76;
    uint16_t _bucketMs = 500;
    uint32_t _bucketStartMs = 0;
    uint32_t _samples = 0;
    uint32_t _rpdHits = 0;
    uint32_t _carrierHits = 0;
    uint32_t _bucketIdx = 0;
};

