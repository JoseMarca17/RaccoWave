#pragma once

#include <Arduino.h>

class WifiScan {
public:
    bool start(bool showHidden);
    void stop();
    void tick();
    bool isActive() const { return _active; }

private:
    bool _active = false;
};

