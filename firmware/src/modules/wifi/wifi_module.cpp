#include "wifi_module.h"
#include "../../core/module_mgr.h"

void WifiModule::appendCapabilities(JsonArray &caps) const {
    caps.add("wifi_scan_2g");
    caps.add("wifi_channel_analyze");
    caps.add("wifi_deauth_detect");
    caps.add("wifi_jam_detect");
    caps.add("wifi_client_detect");
    caps.add("wifi_sniff_pcap");
}

void WifiModule::stop() {
    _scan.stop();
    _analyzer.stop();
    _jamDetect.stop();
    _promisc.stop();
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
        reply["scanning"] = _scan.isActive();
        reply["analyzing"] = _analyzer.isActive();
        reply["jam_detect"] = _jamDetect.isActive();
        reply["promisc_mode"] = static_cast<int>(_promisc.mode());
        reply["channel"] = _promisc.channel();
        reply["hop"] = _promisc.hop();
        reply["deauth_count"] = _promisc.deauthCount();
        reply["probe_count"] = _promisc.probeCount();
        reply["sniff_frames"] = _promisc.sniffFrames();
        return true;
    }

    if (strcmp(cmd, "WIFI_SCAN") == 0) {
        ModuleManager::instance().prepareExclusive(this);
        stop();
        const bool ok = _scan.start(args["hidden"] | true);
        reply["ok"] = ok;
        reply["status"] = ok ? "scanning" : "failed";
        return true;
    }

    if (strcmp(cmd, "WIFI_CHANNEL_ANALYZE") == 0) {
        ModuleManager::instance().prepareExclusive(this);
        stop();
        const bool ok = _analyzer.start();
        reply["ok"] = ok;
        reply["status"] = ok ? "analyzing" : "failed";
        return true;
    }

    if (strcmp(cmd, "WIFI_JAM_DETECT_START") == 0) {
        ModuleManager::instance().prepareExclusive(this);
        stop();
        _jamDetect.start(
            static_cast<uint8_t>(args["channel"] | 1U),
            args["hop"] | true,
            static_cast<uint16_t>(args["threshold_fps"] | 5U)
        );
        reply["ok"] = true;
        reply["mode"] = "jam_detect";
        return true;
    }

    if (strcmp(cmd, "WIFI_DEAUTH_DETECT_START") == 0) {
        ModuleManager::instance().prepareExclusive(this);
        stop();
        _promisc.start(WifiPromiscuous::Mode::DEAUTH_DETECT, args["channel"] | 1U, args["hop"] | true);
        reply["ok"] = true;
        reply["mode"] = "deauth_detect";
        return true;
    }

    if (strcmp(cmd, "WIFI_CLIENT_DETECT_START") == 0) {
        ModuleManager::instance().prepareExclusive(this);
        stop();
        _promisc.start(WifiPromiscuous::Mode::CLIENT_DETECT, args["channel"] | 1U, args["hop"] | true);
        reply["ok"] = true;
        reply["mode"] = "client_detect";
        return true;
    }

    if (strcmp(cmd, "WIFI_SNIFF_START") == 0) {
        ModuleManager::instance().prepareExclusive(this);
        stop();
        _promisc.start(WifiPromiscuous::Mode::SNIFF_PCAP, args["channel"] | 1U, args["hop"] | true);
        reply["ok"] = true;
        reply["mode"] = "sniff_pcap";
        return true;
    }

    if (strcmp(cmd, "WIFI_STOP") == 0 || strcmp(cmd, "WIFI_DEAUTH_DETECT_STOP") == 0 ||
        strcmp(cmd, "WIFI_CLIENT_DETECT_STOP") == 0 || strcmp(cmd, "WIFI_SNIFF_STOP") == 0 ||
        strcmp(cmd, "WIFI_JAM_DETECT_STOP") == 0) {
        stop();
        reply["ok"] = true;
        return true;
    }

    return false;
}

void WifiModule::tick() {
    _scan.tick();
    _analyzer.tick();
    _jamDetect.tick();
    _promisc.tick();
}
