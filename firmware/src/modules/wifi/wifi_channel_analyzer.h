#pragma once

#include <Arduino.h>

// Headless 2.4 GHz channel utilization analyzer (inspired by Bruce channel_analyzer.h).
// Scans channels 1-13 and emits per-channel AP count, peak RSSI and congestion %.
class WifiChannelAnalyzer {
public:
    bool start();
    void stop();
    void tick();
    bool isActive() const { return _active; }

private:
    bool _active = false;
};

