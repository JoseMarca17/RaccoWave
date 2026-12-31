#pragma once

#include "../../core/module.h"

// Adapted headless from Bruce firmware/src/modules/ble/ble_sniffer.cpp
// Uses NimBLE-Arduino for low RAM/Flash footprint on classic ESP32.
// Features: BLE Scan + manufacturer parser, Tracker Detector, Test Beacon,
//           and read-only GATT Explorer. (No BLE Spam / no exploits.)
class BleModule : public IModule {
public:
    const char *id() const override { return "ble"; }
    const char *cmdPrefix() const override { return "BLE_"; }
    void appendCapabilities(JsonArray &caps) const override;

    void stop() override;
    bool handleCommand(
        uint8_t frameId,
        const char *cmd,
        JsonObjectConst args,
        JsonDocument &reply
    ) override;
    void tick() override;
    bool isActive() const override { return _mode != Mode::IDLE; }

private:
    enum class Mode : uint8_t {
        IDLE = 0,
        SCAN = 1,
        TRACKER_DETECT = 2,
        BEACON = 3,
    };

    void ensureInit();

    bool _initialized = false;
    Mode _mode = Mode::IDLE;
    uint32_t _stopAtMs = 0;
};
