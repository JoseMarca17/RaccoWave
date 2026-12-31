#pragma once

#include <Arduino.h>

class Nrf24Sniffer {
public:
    bool start(uint8_t channel, const char *rate, const char *addrHex, uint8_t payloadSize);
    void stop();
    void tick();

    bool isActive() const { return _active; }

private:
    bool _active = false;
    uint8_t _channel = 76;
    uint8_t _payloadSize = 32;
    uint32_t _pktCounter = 0;
};

