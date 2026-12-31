#pragma once

#include <Arduino.h>
#include <IRrecv.h>

class IrRx {
public:
    void setup();
    void start(bool rawMode);
    void stop();
    void pause();
    void resume();
    void tick();

    bool isActive() const { return _active; }
    bool isRaw() const { return _raw; }

private:
    IRrecv *_recv = nullptr;
    decode_results _results{};
    bool _active = false;
    bool _raw = false;
};

