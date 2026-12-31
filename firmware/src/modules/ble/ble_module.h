#pragma once

#include "../../core/module.h"
#include "ble_beacon.h"
#include "ble_scan.h"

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
    bool isActive() const override { return _scan.isActive() || _beacon.isActive(); }

private:
    void ensureInit();

    bool _initialized = false;
    BleScan _scan;
    BleBeacon _beacon;
};
