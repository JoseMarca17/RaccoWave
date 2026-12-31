#include "ble_module.h"
#include "../../core/module_mgr.h"
#include "../../core/protocol/protocol.h"
#include <NimBLEDevice.h>

// Adapted from Bruce firmware/src/modules/ble/ble_sniffer.cpp
static const char *identifyManufacturer(const std::string &payload, uint16_t &companyIdOut, bool &isTrackerOut) {
    companyIdOut = 0;
    isTrackerOut = false;
    if (payload.size() < 2) return "Unknown";

    const uint8_t b0 = static_cast<uint8_t>(payload[0]);
    const uint8_t b1 = static_cast<uint8_t>(payload[1]);
    companyIdOut = static_cast<uint16_t>((b1 << 8) | b0);

    switch (companyIdOut) {
        case 0x004C:
            if (payload.size() >= 4) {
                const uint8_t type = static_cast<uint8_t>(payload[2]);
                const uint8_t sub = static_cast<uint8_t>(payload[3]);
                if (type == 0x12) {
                    isTrackerOut = true;
                    return "Apple FindMy";
                }
                if (type == 0x07 && sub == 0x19) return "Apple Continuity";
                if (type == 0x04 && sub == 0x04) return "Apple Continuity Action";
                if (type == 0x0F && sub == 0x05) return "Apple Nearby Action";
                if (type == 0x10 && sub == 0x14) return "Apple iBeacon";
            }
            return "Apple";
        case 0x0075:
            if (payload.size() >= 4) {
                const uint8_t t = static_cast<uint8_t>(payload[2]);
                const uint8_t s = static_cast<uint8_t>(payload[3]);
                if (t == 0x42 && s == 0x09) return "Samsung Galaxy Buds";
                if (t == 0x01 && s == 0x00) return "Samsung Galaxy Watch";
            }
            return "Samsung";
        case 0xFE2C:
            return "Google FastPair";
        case 0x0600:
            return "Microsoft";
        default:
            return "Unknown";
    }
}

namespace {

volatile bool s_trackerOnly = false;

class RwScanCallbacks : public NimBLEScanCallbacks {
    void onResult(const NimBLEAdvertisedDevice *dev) override {
        const bool hasMfg = dev->haveManufacturerData();
        uint16_t companyId = 0;
        bool isTracker = false;
        const char *mfgLabel = "Unknown";
        std::string mfg;
        if (hasMfg) {
            mfg = dev->getManufacturerData();
            mfgLabel = identifyManufacturer(mfg, companyId, isTracker);
        }

        // Check Tile (0xFEED) / Samsung SmartTag (0xFD5A) service UUIDs
        if (!isTracker && dev->haveServiceUUID()) {
            if (dev->isAdvertisingService(NimBLEUUID(static_cast<uint16_t>(0xFEED)))) {
                isTracker = true;
                mfgLabel = "Tile Tracker";
            } else if (dev->isAdvertisingService(NimBLEUUID(static_cast<uint16_t>(0xFD5A)))) {
                isTracker = true;
                mfgLabel = "Samsung SmartTag";
            }
        }

        if (s_trackerOnly && !isTracker) return;

        JsonDocument ev;
        ev["ev"] = s_trackerOnly ? "ble_tracker" : "ble_adv";
        ev["mac"] = dev->getAddress().toString().c_str();
        ev["addr_type"] = dev->getAddressType();
        ev["rssi"] = dev->getRSSI();
        ev["tracker"] = isTracker;
        if (dev->haveName()) {
            ev["name"] = dev->getName().c_str();
        }
        if (dev->haveTXPower()) {
            ev["tx_pwr"] = dev->getTXPower();
        }
        if (hasMfg) {
            ev["mfg_label"] = mfgLabel;
            ev["mfg_id"] = companyId;
            char hexBuf[65];
            size_t len = mfg.size() > 32 ? 32 : mfg.size();
            for (size_t i = 0; i < len; ++i) {
                snprintf(hexBuf + i * 2, 3, "%02X", static_cast<uint8_t>(mfg[i]));
            }
            hexBuf[len * 2] = '\0';
            ev["mfg_hex"] = hexBuf;
        }
        RwProtocol::emitEvent(ev);
    }
};

RwScanCallbacks s_scanCbs;

} // namespace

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
    if (_mode == Mode::SCAN || _mode == Mode::TRACKER_DETECT) {
        NimBLEScan *scan = NimBLEDevice::getScan();
        if (scan) scan->stop();
    } else if (_mode == Mode::BEACON) {
        NimBLEAdvertising *adv = NimBLEDevice::getAdvertising();
        if (adv) adv->stop();
    }
    s_trackerOnly = false;
    _mode = Mode::IDLE;
    _stopAtMs = 0;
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
        s_trackerOnly = (strcmp(cmd, "BLE_TRACKER_START") == 0);
        NimBLEScan *scan = NimBLEDevice::getScan();
        scan->setScanCallbacks(&s_scanCbs, true);
        scan->setActiveScan(args["active"] | true);
        scan->setInterval(100);
        scan->setWindow(80);
        const uint32_t durationS = args["duration_s"] | 0U;
        scan->start(durationS * 1000U, false);
        _mode = s_trackerOnly ? Mode::TRACKER_DETECT : Mode::SCAN;
        _stopAtMs = durationS > 0 ? (millis() + durationS * 1000U) : 0;
        reply["ok"] = true;
        reply["mode"] = s_trackerOnly ? "tracker_detect" : "scan";
        return true;
    }

    if (strcmp(cmd, "BLE_BEACON_START") == 0) {
        ModuleManager::instance().prepareExclusive(this);
        stop();
        ensureInit();
        const char *name = args["name"] | "RaccoWave-Test";
        NimBLEAdvertising *adv = NimBLEDevice::getAdvertising();
        adv->stop();
        NimBLEAdvertisementData data;
        data.setName(name);
        data.setFlags(0x06);
        adv->setAdvertisementData(data);
        const bool ok = adv->start();
        _mode = ok ? Mode::BEACON : Mode::IDLE;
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
        NimBLEClient *client = NimBLEDevice::createClient();
        const uint8_t addrType = static_cast<uint8_t>(args["addr_type"] | 0U);
        NimBLEAddress addr(std::string(mac), addrType);
        if (!client->connect(addr)) {
            NimBLEDevice::deleteClient(client);
            reply["ok"] = false;
            reply["error"] = "connect_failed";
            return true;
        }
        const auto &svcs = client->getServices(true);
        size_t svcCount = 0;
        for (NimBLERemoteService *svc : svcs) {
            if (!svc) continue;
            svcCount++;
            JsonDocument ev;
            ev["ev"] = "ble_gatt_svc";
            ev["mac"] = mac;
            ev["uuid"] = svc->getUUID().toString().c_str();
            JsonArray chArr = ev["chars"].to<JsonArray>();
            const auto &chars = svc->getCharacteristics(true);
            for (NimBLERemoteCharacteristic *ch : chars) {
                if (!ch) continue;
                JsonObject o = chArr.add<JsonObject>();
                o["uuid"] = ch->getUUID().toString().c_str();
                o["r"] = ch->canRead();
                o["w"] = ch->canWrite();
                o["n"] = ch->canNotify();
            }
            RwProtocol::emitEvent(ev);
        }
        client->disconnect();
        NimBLEDevice::deleteClient(client);
        reply["ok"] = true;
        reply["services"] = svcCount;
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
    if ((_mode == Mode::SCAN || _mode == Mode::TRACKER_DETECT) && _stopAtMs > 0 && millis() >= _stopAtMs) {
        stop();
        JsonDocument ev;
        ev["ev"] = "ble_scan_done";
        RwProtocol::emitEvent(ev);
    }
}
