#include "ble_module.h"
#include "../../core/module_mgr.h"
#include "../../core/protocol/protocol.h"
#include <NimBLEDevice.h>

// Adapted from Bruce firmware/src/modules/ble/ble_sniffer.cpp
static const char *identifyManufacturer(const std::string &payload, uint16_t &companyIdOut) {
    companyIdOut = 0;
    if (payload.size() < 2) return "Unknown";

    const uint8_t b0 = static_cast<uint8_t>(payload[0]);
    const uint8_t b1 = static_cast<uint8_t>(payload[1]);
    companyIdOut = static_cast<uint16_t>((b1 << 8) | b0);

    switch (companyIdOut) {
        case 0x004C:
            if (payload.size() >= 4) {
                const uint8_t type = static_cast<uint8_t>(payload[2]);
                const uint8_t sub = static_cast<uint8_t>(payload[3]);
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

class RwScanCallbacks : public NimBLEScanCallbacks {
    void onResult(const NimBLEAdvertisedDevice *dev) override {
        JsonDocument ev;
        ev["ev"] = "ble_adv";
        ev["mac"] = dev->getAddress().toString().c_str();
        ev["addr_type"] = dev->getAddressType();
        ev["rssi"] = dev->getRSSI();
        if (dev->haveName()) {
            ev["name"] = dev->getName().c_str();
        }
        if (dev->haveTXPower()) {
            ev["tx_pwr"] = dev->getTXPower();
        }
        if (dev->haveManufacturerData()) {
            const std::string mfg = dev->getManufacturerData();
            uint16_t companyId = 0;
            ev["mfg_label"] = identifyManufacturer(mfg, companyId);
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

void BleModule::appendCapabilities(JsonArray &caps) const {
    caps.add("ble_scan");
}

void BleModule::stop() {
    if (_scanning) {
        NimBLEScan *scan = NimBLEDevice::getScan();
        if (scan) scan->stop();
        _scanning = false;
        _stopAtMs = 0;
    }
}

bool BleModule::handleCommand(
    uint8_t frameId,
    const char *cmd,
    JsonObjectConst args,
    JsonDocument &reply
) {
    (void)frameId;

    if (strcmp(cmd, "BLE_SCAN_START") == 0) {
        ModuleManager::instance().prepareExclusive(this);
        if (!_initialized) {
            NimBLEDevice::init("");
            _initialized = true;
        }
        NimBLEScan *scan = NimBLEDevice::getScan();
        scan->setScanCallbacks(&s_scanCbs, true);
        scan->setActiveScan(args["active"] | true);
        scan->setInterval(100);
        scan->setWindow(80);
        const uint32_t durationS = args["duration_s"] | 0U;
        scan->start(durationS * 1000U, false);
        _scanning = true;
        _stopAtMs = durationS > 0 ? (millis() + durationS * 1000U) : 0;
        reply["ok"] = true;
        reply["scanning"] = true;
        return true;
    }

    if (strcmp(cmd, "BLE_SCAN_STOP") == 0) {
        stop();
        reply["ok"] = true;
        reply["scanning"] = false;
        return true;
    }

    return false;
}

void BleModule::tick() {
    if (_scanning && _stopAtMs > 0 && millis() >= _stopAtMs) {
        stop();
        JsonDocument ev;
        ev["ev"] = "ble_scan_done";
        RwProtocol::emitEvent(ev);
    }
}
