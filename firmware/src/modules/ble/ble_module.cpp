#include "ble_module.h"
#include "ble_gatt.h"
#include "../../core/module_mgr.h"
#include <NimBLEDevice.h>

void BleModule::ensureInit() {
    if (!_initialized) {
        NimBLEDevice::init("RaccoWave");
        _initialized = true;
    }
}

void BleModule::appendCapabilities(JsonArray &caps) const {
    caps.add("ble_scan");
    caps.add("ble_tracker_detect");
    caps.add("ble_beacon");
    caps.add("ble_gatt_explore");
}

void BleModule::stop() {
    _scan.stop();
    _beacon.stop();
}

bool BleModule::handleCommand(
    uint8_t frameId,
    const char *cmd,
    JsonObjectConst args,
    JsonDocument &reply
) {
    (void)frameId;

    if (strcmp(cmd, "BLE_SCAN_START") == 0 || strcmp(cmd, "BLE_TRACKER_START") == 0) {
        ModuleManager::instance().prepareExclusive(this);
        stop();
        ensureInit();
        const bool trackerOnly = (strcmp(cmd, "BLE_TRACKER_START") == 0);
        _scan.start(trackerOnly, args["active"] | true, args["duration_s"] | 0U);
        reply["ok"] = true;
        reply["mode"] = trackerOnly ? "tracker_detect" : "scan";
        return true;
    }

    if (strcmp(cmd, "BLE_BEACON_START") == 0) {
        ModuleManager::instance().prepareExclusive(this);
        stop();
        ensureInit();
        const char *name = args["name"] | "RaccoWave-Test";
        const bool ok = _beacon.start(name);
        reply["ok"] = ok;
        reply["name"] = name;
        return true;
    }

    if (strcmp(cmd, "BLE_GATT_INSPECT") == 0) {
        const char *mac = args["mac"] | "";
        if (mac[0] == '\0') {
            reply["ok"] = false;
            reply["error"] = "missing_mac";
            return true;
        }
        ModuleManager::instance().prepareExclusive(this);
        stop();
        ensureInit();
        const int count = BleGatt::inspect(mac, static_cast<uint8_t>(args["addr_type"] | 0U));
        reply["ok"] = (count >= 0);
        if (count >= 0) reply["services"] = count;
        else reply["error"] = "connect_failed";
        return true;
    }

    if (strcmp(cmd, "BLE_SCAN_STOP") == 0 || strcmp(cmd, "BLE_TRACKER_STOP") == 0 ||
        strcmp(cmd, "BLE_BEACON_STOP") == 0 || strcmp(cmd, "BLE_STOP") == 0) {
        stop();
        reply["ok"] = true;
        return true;
    }

    return false;
}

void BleModule::tick() {
    _scan.tick();
}
