#pragma once

#include "../../core/module.h"

// Adapted headless from Bruce firmware/src/modules/ble/ble_sniffer.cpp
// Uses NimBLE-Arduino for low RAM/Flash footprint on classic ESP32.
// Phase 4 expands this with GATT Explorer, Tracker Detector, Beacon & BLE HID.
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
    bool isActive() const override { return _scanning; }

private:
    bool _initialized = false;
    bool _scanning = false;
    uint32_t _stopAtMs = 0;
};
