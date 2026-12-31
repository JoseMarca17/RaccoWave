#pragma once

#include <Arduino.h>

// BLE scanner + Tracker Detector (adapted from Bruce ble_sniffer.cpp).
class BleScan {
public:
    void start(bool trackerOnly, bool activeScan, uint32_t durationS);
    void stop();
    void tick();
    bool isActive() const { return _active; }

private:
    bool _active = false;
    uint32_t _stopAtMs = 0;
};

