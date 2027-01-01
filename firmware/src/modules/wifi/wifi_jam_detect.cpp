#include "wifi_jam_detect.h"
#include "../../core/protocol/protocol.h"
#include <WiFi.h>
#include <esp_wifi.h>

namespace {
volatile uint32_t s_windowHits = 0;
volatile int8_t s_lastRssi = -127;

void IRAM_ATTR onJamDetectRx(void *buf, wifi_promiscuous_pkt_type_t type) {
    if (type != WIFI_PKT_MGMT) return;
    const auto *pkt = static_cast<const wifi_promiscuous_pkt_t *>(buf);
    if (pkt->rx_ctrl.sig_len < 24) return;
    const uint8_t subtype = (pkt->payload[0] >> 4) & 0x0F;
    if (subtype == 0x0C || subtype == 0x0A) {
        __atomic_fetch_add(&s_windowHits, 1, __ATOMIC_RELAXED);
        s_lastRssi = static_cast<int8_t>(pkt->rx_ctrl.rssi);
    }
}
} // namespace

void WifiJamDetect::start(uint8_t channel, bool hop, uint16_t thresholdPerSec) {
    _channel = (channel >= 1 && channel <= 13) ? channel : 1;
    _hop = hop;
    _thresholdPerSec = thresholdPerSec > 0 ? thresholdPerSec : 5;
    s_windowHits = 0;
    _lastHopMs = millis();
    _windowStartMs = millis();

    WiFi.mode(WIFI_STA);
    WiFi.disconnect(false, false);
    esp_wifi_set_channel(_channel, WIFI_SECOND_CHAN_NONE);
    esp_wifi_set_promiscuous_rx_cb(onJamDetectRx);
    esp_wifi_set_promiscuous(true);
    _active = true;
}

void WifiJamDetect::stop() {
    if (_active) {
        esp_wifi_set_promiscuous(false);
        esp_wifi_set_promiscuous_rx_cb(nullptr);
        _active = false;
    }
}

void WifiJamDetect::tick() {
    if (!_active) return;

    if (_hop && (millis() - _lastHopMs >= 250)) {
        _lastHopMs = millis();
        _channel = (_channel % 13) + 1;
        esp_wifi_set_channel(_channel, WIFI_SECOND_CHAN_NONE);
    }

    if (millis() - _windowStartMs >= 1000) {
        _windowStartMs = millis();
        const uint32_t hits = __atomic_exchange_n(&s_windowHits, 0, __ATOMIC_RELAXED);
        if (hits >= _thresholdPerSec) {
            JsonDocument ev;
            ev["ev"] = "wifi_jam_alert";
            ev["ch"] = _channel;
            ev["deauth_per_sec"] = hits;
            ev["threshold"] = _thresholdPerSec;
            ev["rssi"] = s_lastRssi;
            RwProtocol::emitEvent(ev);
        }
    }
}

