#include "wifi_module.h"
#include "../../core/module_mgr.h"
#include "../../core/protocol/protocol.h"
#include <WiFi.h>

void WifiModule::appendCapabilities(JsonArray &caps) const {
    caps.add("wifi_scan_2g");
}

void WifiModule::stop() {
    if (_scanning) {
        WiFi.scanDelete();
        _scanning = false;
    }
}

bool WifiModule::handleCommand(
    uint8_t frameId,
    const char *cmd,
    JsonObjectConst args,
    JsonDocument &reply
) {
    (void)frameId;

    if (strcmp(cmd, "WIFI_SCAN") == 0) {
        ModuleManager::instance().prepareExclusive(this);
        const bool showHidden = args["hidden"] | true;
        WiFi.mode(WIFI_STA);
        WiFi.disconnect(false, false);
        const int res = WiFi.scanNetworks(true, showHidden);
        _scanning = (res == WIFI_SCAN_RUNNING);
        reply["ok"] = _scanning;
        reply["status"] = _scanning ? "scanning" : "failed";
        return true;
    }

    if (strcmp(cmd, "WIFI_STOP") == 0) {
        stop();
        reply["ok"] = true;
        return true;
    }

    return false;
}

void WifiModule::tick() {
    if (!_scanning) return;
    const int n = WiFi.scanComplete();
    if (n == WIFI_SCAN_RUNNING) return;

    JsonDocument done;
    done["ev"] = "wifi_scan_done";
    done["count"] = n >= 0 ? n : 0;

    if (n > 0) {
        for (int i = 0; i < n; ++i) {
            JsonDocument ap;
            ap["ev"] = "wifi_ap";
            ap["ssid"] = WiFi.SSID(i);
            ap["bssid"] = WiFi.BSSIDstr(i);
            ap["rssi"] = WiFi.RSSI(i);
            ap["ch"] = WiFi.channel(i);
            ap["enc"] = static_cast<int>(WiFi.encryptionType(i));
            RwProtocol::emitEvent(ap);
        }
    }

    RwProtocol::emitEvent(done);
    WiFi.scanDelete();
    _scanning = false;
}
