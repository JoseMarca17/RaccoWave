#include "ble_scan.h"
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
        case 0xFE2C: return "Google FastPair";
        case 0x0600: return "Microsoft";
        default: return "Unknown";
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
        if (dev->haveName()) ev["name"] = dev->getName().c_str();
        if (dev->haveTXPower()) ev["tx_pwr"] = dev->getTXPower();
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

void BleScan::start(bool trackerOnly, bool activeScan, uint32_t durationS) {
    s_trackerOnly = trackerOnly;
    NimBLEScan *scan = NimBLEDevice::getScan();
    scan->setScanCallbacks(&s_scanCbs, true);
    scan->setActiveScan(activeScan);
    scan->setInterval(100);
    scan->setWindow(80);
    scan->start(durationS * 1000U, false);
    _active = true;
    _stopAtMs = durationS > 0 ? (millis() + durationS * 1000U) : 0;
}

void BleScan::stop() {
    if (_active) {
        NimBLEScan *scan = NimBLEDevice::getScan();
        if (scan) scan->stop();
        _active = false;
        _stopAtMs = 0;
    }
    s_trackerOnly = false;
}

void BleScan::tick() {
    if (_active && _stopAtMs > 0 && millis() >= _stopAtMs) {
        stop();
        JsonDocument ev;
        ev["ev"] = "ble_scan_done";
        RwProtocol::emitEvent(ev);
    }
}

