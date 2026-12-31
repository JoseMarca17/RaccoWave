#include "ble_gatt.h"
#include "../../core/protocol/protocol.h"
#include <NimBLEDevice.h>

namespace BleGatt {

int inspect(const char *mac, uint8_t addrType) {
    NimBLEClient *client = NimBLEDevice::createClient();
    NimBLEAddress addr(std::string(mac), addrType);
    if (!client->connect(addr)) {
        NimBLEDevice::deleteClient(client);
        return -1;
    }
    const auto &svcs = client->getServices(true);
    int svcCount = 0;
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
    return svcCount;
}

} // namespace BleGatt

