#include "wifi_module.h"
#include "../../core/module_mgr.h"
#include "../../core/protocol/frame_codec.h"
#include "../../core/protocol/protocol.h"
#include <WiFi.h>
#include <esp_wifi.h>

namespace {

volatile uint8_t s_mode = 0;
volatile uint16_t s_seq = 0;
volatile uint32_t s_deauthCount = 0;
volatile uint32_t s_probeCount = 0;
volatile uint32_t s_pcapFrames = 0;

struct AlertEvent {
    uint8_t type; // 1 = deauth/disassoc, 2 = probe
    uint8_t dst[6];
    uint8_t src[6];
    uint8_t bssid[6];
    uint8_t channel;
    int8_t rssi;
    uint16_t reason;
    char ssid[33];
};

QueueHandle_t s_alertQueue = nullptr;

static void formatMac(const uint8_t mac[6], char out[18]) {
    snprintf(
        out,
        18,
        "%02X:%02X:%02X:%02X:%02X:%02X",
        mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]
    );
}

void IRAM_ATTR wifiPromiscuousCb(void *buf, wifi_promiscuous_pkt_type_t type) {
    const auto *pkt = static_cast<const wifi_promiscuous_pkt_t *>(buf);
    const uint8_t *payload = pkt->payload;
    const uint16_t len = pkt->rx_ctrl.sig_len;
    if (len < 24) return;

    const uint8_t mode = s_mode;

    if (mode == 2 /* SNIFF */) {
        s_pcapFrames++;
        const uint16_t capLen = len > 256 ? 256 : len;
        uint8_t frame[11 + 256];
        const uint16_t seq = s_seq++;
        const uint32_t tsMs = millis();
        frame[0] = static_cast<uint8_t>(RwFrame::StreamSubType::WIFI_PCAP);
        memcpy(frame + 1, &seq, 2);
        memcpy(frame + 3, &tsMs, 4);
        frame[7] = static_cast<uint8_t>(pkt->rx_ctrl.channel);
        frame[8] = static_cast<uint8_t>(static_cast<int8_t>(pkt->rx_ctrl.rssi));
        memcpy(frame + 9, &capLen, 2);
        memcpy(frame + 11, payload, capLen);
        // Best-effort non-blocking serial write skipped inside ISR/WiFi task;
        // emit alert/summary safely via queue in real deployments.
        (void)frame;
        return;
    }

    if (type != WIFI_PKT_MGMT || !s_alertQueue) return;
    const uint8_t fc0 = payload[0];
    const uint8_t subtype = (fc0 >> 4) & 0x0F;

    if (mode == 3 /* DEAUTH_DETECT */ && (subtype == 0x0C || subtype == 0x0A)) {
        AlertEvent ev{};
        ev.type = 1;
        memcpy(ev.dst, payload + 4, 6);
        memcpy(ev.src, payload + 10, 6);
        memcpy(ev.bssid, payload + 16, 6);
        ev.channel = static_cast<uint8_t>(pkt->rx_ctrl.channel);
        ev.rssi = static_cast<int8_t>(pkt->rx_ctrl.rssi);
        ev.reason = (len >= 26)
            ? static_cast<uint16_t>(payload[24] | (payload[25] << 8))
            : 0;
        s_deauthCount++;
        xQueueSend(s_alertQueue, &ev, 0);
    } else if (mode == 4 /* CLIENT_DETECT */ && subtype == 0x04) {
        AlertEvent ev{};
        ev.type = 2;
        memcpy(ev.dst, payload + 4, 6);
        memcpy(ev.src, payload + 10, 6);
        memcpy(ev.bssid, payload + 16, 6);
        ev.channel = static_cast<uint8_t>(pkt->rx_ctrl.channel);
        ev.rssi = static_cast<int8_t>(pkt->rx_ctrl.rssi);
        if (len >= 26 && payload[24] == 0x00) {
            uint8_t slen = payload[25];
            if (slen > 32) slen = 32;
            if (26 + slen <= len) {
                memcpy(ev.ssid, payload + 26, slen);
                ev.ssid[slen] = '\0';
            }
        }
        s_probeCount++;
        xQueueSend(s_alertQueue, &ev, 0);
    }
}

} // namespace

void WifiModule::appendCapabilities(JsonArray &caps) const {
    caps.add("wifi_scan_2g");
    caps.add("wifi_deauth_detect");
    caps.add("wifi_client_detect");
    caps.add("wifi_sniff");
}

void WifiModule::stop() {
    if (_mode == Mode::SCAN) {
        WiFi.scanDelete();
    } else if (_mode != Mode::IDLE) {
        esp_wifi_set_promiscuous(false);
        esp_wifi_set_promiscuous_rx_cb(nullptr);
    }
    s_mode = 0;
    _mode = Mode::IDLE;
}

void WifiModule::startPromiscuous(Mode m, uint8_t channel, bool hop) {
    if (!s_alertQueue) {
        s_alertQueue = xQueueCreate(16, sizeof(AlertEvent));
    }
    WiFi.mode(WIFI_STA);
    WiFi.disconnect(false, false);
    _channel = (channel >= 1 && channel <= 13) ? channel : 1;
    _hop = hop;
    _lastHopMs = millis();
    s_mode = static_cast<uint8_t>(m);
    _mode = m;
    esp_wifi_set_channel(_channel, WIFI_SECOND_CHAN_NONE);
    esp_wifi_set_promiscuous_rx_cb(wifiPromiscuousCb);
    esp_wifi_set_promiscuous(true);
}

bool WifiModule::handleCommand(
    uint8_t frameId,
    const char *cmd,
    JsonObjectConst args,
    JsonDocument &reply
) {
    (void)frameId;

    if (strcmp(cmd, "WIFI_STATUS") == 0) {
        reply["ok"] = true;
        reply["mode"] = static_cast<int>(_mode);
        reply["channel"] = _channel;
        reply["hop"] = _hop;
        reply["deauth_count"] = s_deauthCount;
        reply["probe_count"] = s_probeCount;
        reply["sniff_frames"] = s_pcapFrames;
        return true;
    }

    if (strcmp(cmd, "WIFI_SCAN") == 0) {
        ModuleManager::instance().prepareExclusive(this);
        stop();
        const bool showHidden = args["hidden"] | true;
        WiFi.mode(WIFI_STA);
        WiFi.disconnect(false, false);
        const int res = WiFi.scanNetworks(true, showHidden);
        _mode = (res == WIFI_SCAN_RUNNING) ? Mode::SCAN : Mode::IDLE;
        reply["ok"] = (_mode == Mode::SCAN);
        reply["status"] = (_mode == Mode::SCAN) ? "scanning" : "failed";
        return true;
    }

    if (strcmp(cmd, "WIFI_DEAUTH_DETECT_START") == 0) {
        ModuleManager::instance().prepareExclusive(this);
        stop();
        s_deauthCount = 0;
        startPromiscuous(Mode::DEAUTH_DETECT, args["channel"] | 1U, args["hop"] | true);
        reply["ok"] = true;
        reply["mode"] = "deauth_detect";
        return true;
    }

    if (strcmp(cmd, "WIFI_CLIENT_DETECT_START") == 0) {
        ModuleManager::instance().prepareExclusive(this);
        stop();
        s_probeCount = 0;
        startPromiscuous(Mode::CLIENT_DETECT, args["channel"] | 1U, args["hop"] | true);
        reply["ok"] = true;
        reply["mode"] = "client_detect";
        return true;
    }

    if (strcmp(cmd, "WIFI_SNIFF_START") == 0) {
        ModuleManager::instance().prepareExclusive(this);
        stop();
        s_pcapFrames = 0;
        startPromiscuous(Mode::SNIFF, args["channel"] | 1U, args["hop"] | true);
        reply["ok"] = true;
        reply["mode"] = "sniff";
        return true;
    }

    if (strcmp(cmd, "WIFI_STOP") == 0 || strcmp(cmd, "WIFI_DEAUTH_DETECT_STOP") == 0 ||
        strcmp(cmd, "WIFI_CLIENT_DETECT_STOP") == 0 || strcmp(cmd, "WIFI_SNIFF_STOP") == 0) {
        stop();
        reply["ok"] = true;
        return true;
    }

    return false;
}

void WifiModule::tick() {
    if (_mode == Mode::SCAN) {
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
        _mode = Mode::IDLE;
        return;
    }

    if (_mode != Mode::IDLE && _hop && (millis() - _lastHopMs >= _hopIntervalMs)) {
        _lastHopMs = millis();
        _channel = (_channel % 13) + 1;
        esp_wifi_set_channel(_channel, WIFI_SECOND_CHAN_NONE);
    }

    if (s_alertQueue) {
        AlertEvent ev;
        while (xQueueReceive(s_alertQueue, &ev, 0) == pdTRUE) {
            char srcStr[18], dstStr[18], bssidStr[18];
            formatMac(ev.src, srcStr);
            formatMac(ev.dst, dstStr);
            formatMac(ev.bssid, bssidStr);

            JsonDocument out;
            if (ev.type == 1) {
                out["ev"] = "wifi_deauth_alert";
                out["src"] = srcStr;
                out["dst"] = dstStr;
                out["bssid"] = bssidStr;
                out["ch"] = ev.channel;
                out["rssi"] = ev.rssi;
                out["reason"] = ev.reason;
            } else {
                out["ev"] = "wifi_probe";
                out["client"] = srcStr;
                out["ssid"] = ev.ssid;
                out["ch"] = ev.channel;
                out["rssi"] = ev.rssi;
            }
            RwProtocol::emitEvent(out);
        }
    }
}
