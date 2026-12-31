#include "ble_beacon.h"
#include <NimBLEDevice.h>

bool BleBeacon::start(const char *name) {
    NimBLEAdvertising *adv = NimBLEDevice::getAdvertising();
    adv->stop();
    NimBLEAdvertisementData data;
    data.setName(name);
    data.setFlags(0x06);
    adv->setAdvertisementData(data);
    _active = adv->start();
    return _active;
}

void BleBeacon::stop() {
    if (_active) {
        NimBLEAdvertising *adv = NimBLEDevice::getAdvertising();
        if (adv) adv->stop();
        _active = false;
    }
}

