#pragma once

#include <Arduino.h>

class BleBeacon {
public:
    bool start(const char *name);
    void stop();
    bool isActive() const { return _active; }

private:
    bool _active = false;
};

