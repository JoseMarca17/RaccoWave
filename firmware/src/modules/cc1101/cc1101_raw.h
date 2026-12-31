#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>

class Cc1101Raw {
public:
    bool startRx(float freqMhz);
    void stopRx();
    void tickRx();
    bool replayTx(float freqMhz, JsonArrayConst timings, uint8_t repeat);

    bool isRxActive() const { return _rxActive; }

private:
    bool _rxActive = false;
    float _freqMhz = 433.92f;
    uint32_t _lastTickMs = 0;
};

