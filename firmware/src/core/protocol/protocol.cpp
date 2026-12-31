#include "protocol.h"
#include "../module_mgr.h"
#include <Preferences.h>
#include <esp_heap_caps.h>
#include <esp_system.h>

#ifndef RACCOWAVE_FW_VERSION
#define RACCOWAVE_FW_VERSION "0.1.0"
#endif

namespace RwProtocol {

namespace {

char s_deviceId[16] = {0};

void initDeviceId() {
    Preferences prefs;
    prefs.begin("raccowave", false);
    String saved = prefs.getString("dev_id", "");
    if (saved.length() == 0) {
        uint64_t mac = ESP.getEfuseMac();
        uint32_t idNum = static_cast<uint32_t>((mac >> 16) ^ (mac & 0xFFFFFF)) & 0xFFFFFFF;
        char buf[16];
        snprintf(buf, sizeof(buf), "RW%07lX", static_cast<unsigned long>(idNum));
        saved = buf;
        prefs.putString("dev_id", saved);
    }
    prefs.end();
    strncpy(s_deviceId, saved.c_str(), sizeof(s_deviceId) - 1);
}

void handleFrame(RwFrame::Type type, uint8_t id, const uint8_t *payload, size_t len) {
    if (type != RwFrame::Type::COMMAND || !payload || len == 0) return;

    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, payload, len);
    if (err) {
        sendError(id, "", "invalid_json");
        return;
    }

    const char *cmd = doc["cmd"] | "";
    if (cmd[0] == '\0') {
        sendError(id, "", "missing_cmd");
        return;
    }

    JsonDocument reply;
    reply["cmd"] = cmd;

    // Core system commands
    if (strcmp(cmd, "PING") == 0) {
        reply["ok"] = true;
        reply["fw"] = RACCOWAVE_FW_VERSION;
        reply["device_id"] = deviceId();
        reply["uptime_ms"] = millis();
        sendResponse(id, reply);
        return;
    }

    if (strcmp(cmd, "STATUS") == 0) {
        reply["ok"] = true;
        reply["fw"] = RACCOWAVE_FW_VERSION;
        reply["device_id"] = deviceId();
        reply["transport"] = "uart0";
        reply["uptime_ms"] = millis();
        reply["heap_free"] = ESP.getFreeHeap();
        reply["heap_max_blk"] = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);
        reply["cpu_mhz"] = getCpuFrequencyMhz();
        reply["flash_bytes"] = ESP.getFlashChipSize();
        reply["active"] = ModuleManager::instance().activeModuleId();
        JsonArray caps = reply["caps"].to<JsonArray>();
        ModuleManager::instance().fillCapabilities(caps);
        sendResponse(id, reply);
        return;
    }

    if (strcmp(cmd, "STOP_ALL") == 0) {
        ModuleManager::instance().stopAll();
        reply["ok"] = true;
        reply["active"] = "idle";
        sendResponse(id, reply);
        return;
    }

    if (strcmp(cmd, "SET_BAUD") == 0) {
        const uint32_t baud = doc["baud"] | 115200U;
        if (baud != 115200 && baud != 230400 && baud != 460800 && baud != 921600) {
            sendError(id, cmd, "unsupported_baud");
            return;
        }
        reply["ok"] = true;
        reply["baud"] = baud;
        sendResponse(id, reply);
        Serial.flush();
        delay(20);
        Serial.updateBaudRate(baud);
        return;
    }

    // Dispatch to registered drop-in modules
    JsonObjectConst args = doc.as<JsonObjectConst>();
    if (ModuleManager::instance().dispatch(id, cmd, args, reply)) {
        if (!reply["ok"].is<bool>()) reply["ok"] = true;
        sendResponse(id, reply);
        return;
    }

    sendError(id, cmd, "unknown_cmd");
}

} // namespace

void begin(uint32_t baud) {
    initDeviceId();
    RwFrame::begin(baud);
}

void poll() {
    RwFrame::poll(handleFrame);
}

bool emitEvent(const JsonDocument &doc) {
    static char buf[RwFrame::MAX_PAYLOAD_SIZE];
    size_t n = serializeJson(doc, buf, sizeof(buf));
    if (n == 0 || n >= sizeof(buf)) return false;
    return RwFrame::sendJson(RwFrame::Type::EVENT, 0, buf, n);
}

bool sendResponse(uint8_t frameId, const JsonDocument &doc) {
    static char buf[RwFrame::MAX_PAYLOAD_SIZE];
    size_t n = serializeJson(doc, buf, sizeof(buf));
    if (n == 0 || n >= sizeof(buf)) return false;
    return RwFrame::sendJson(RwFrame::Type::RESPONSE, frameId, buf, n);
}

bool sendError(uint8_t frameId, const char *cmd, const char *errorMsg) {
    JsonDocument doc;
    doc["ok"] = false;
    if (cmd && cmd[0] != '\0') doc["cmd"] = cmd;
    doc["error"] = errorMsg ? errorMsg : "error";
    return sendResponse(frameId, doc);
}

const char *deviceId() {
    return s_deviceId;
}

} // namespace RwProtocol

