#include "wifi_channel_analyzer.h"
#include "../../core/protocol/protocol.h"
#include <WiFi.h>

bool WifiChannelAnalyzer::start() {
    WiFi.mode(WIFI_STA);
    WiFi.disconnect(false, false);
    const int res = WiFi.scanNetworks(true, true);
    _active = (res == WIFI_SCAN_RUNNING);
    return _active;
}

void WifiChannelAnalyzer::stop() {
    if (_active) {
        WiFi.scanDelete();
        _active = false;
    }
}

void WifiChannelAnalyzer::tick() {
    if (!_active) return;
    const int n = WiFi.scanComplete();
    if (n == WIFI_SCAN_RUNNING) return;

    uint8_t apCount[14] = {0};
    int8_t peakRssi[14];
    uint16_t score[14] = {0};
    for (int ch = 1; ch <= 13; ++ch) peakRssi[ch] = -127;

    if (n > 0) {
        for (int i = 0; i < n; ++i) {
            const int ch = WiFi.channel(i);
            const int rssi = WiFi.RSSI(i);
            if (ch < 1 || ch > 13) continue;
            apCount[ch]++;
            if (rssi > peakRssi[ch]) peakRssi[ch] = static_cast<int8_t>(rssi);
            // Weight each AP by relative signal strength (0..40 points)
            const int w = rssi < -100 ? 0 : (rssi > -40 ? 40 : (rssi + 100) * 2 / 3);
            score[ch] += static_cast<uint16_t>(w);
            // Overlapping adjacent channel contribution
            if (ch > 1) score[ch - 1] += static_cast<uint16_t>(w / 3);
            if (ch < 13) score[ch + 1] += static_cast<uint16_t>(w / 3);
        }
    }

    int bestCh = 1;
    uint16_t bestScore = score[1];
    for (int ch = 2; ch <= 13; ++ch) {
        if (score[ch] < bestScore) {
            bestScore = score[ch];
            bestCh = ch;
        }
    }

    JsonDocument ev;
    ev["ev"] = "wifi_channel_stats";
    ev["total_aps"] = n >= 0 ? n : 0;
    ev["best_ch"] = bestCh;
    JsonArray arr = ev["channels"].to<JsonArray>();
    for (int ch = 1; ch <= 13; ++ch) {
        JsonObject o = arr.add<JsonObject>();
        o["ch"] = ch;
        o["aps"] = apCount[ch];
        o["peak_rssi"] = peakRssi[ch];
        const uint16_t loadPct = score[ch] > 100 ? 100 : score[ch];
        o["load_pct"] = loadPct;
    }
    RwProtocol::emitEvent(ev);

    WiFi.scanDelete();
    _active = false;
}

