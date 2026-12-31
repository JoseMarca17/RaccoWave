#include "wifi_scan.h"
#include "../../core/protocol/protocol.h"
#include <WiFi.h>

bool WifiScan::start(bool showHidden) {
    WiFi.mode(WIFI_STA);
    WiFi.disconnect(false, false);
    const int res = WiFi.scanNetworks(true, showHidden);
    _active = (res == WIFI_SCAN_RUNNING);
    return _active;
}

void WifiScan::stop() {
    if (_active) {
        WiFi.scanDelete();
        _active = false;
    }
}

void WifiScan::tick() {
    if (!_active) return;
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
            ap["hidden"] = (WiFi.SSID(i).length() == 0);
            ap["bssid"] = WiFi.BSSIDstr(i);
            ap["rssi"] = WiFi.RSSI(i);
            ap["ch"] = WiFi.channel(i);
            ap["enc"] = static_cast<int>(WiFi.encryptionType(i));
            RwProtocol::emitEvent(ap);
        }
    }
    RwProtocol::emitEvent(done);
    WiFi.scanDelete();
    _active = false;
}

