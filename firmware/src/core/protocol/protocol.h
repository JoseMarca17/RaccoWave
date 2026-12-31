#pragma once

#include "frame_codec.h"
#include <ArduinoJson.h>

namespace RwProtocol {

void begin(uint32_t baud = 115200);
void poll();

// Emit an unsolicited JSON EVENT frame (id = 0)
bool emitEvent(const JsonDocument &doc);

// Emit a JSON RESPONSE frame correlated with `frameId`
bool sendResponse(uint8_t frameId, const JsonDocument &doc);

// Convenience error response
bool sendError(uint8_t frameId, const char *cmd, const char *errorMsg);

// Persistent device ID stored in NVS (format: RWxxxxxxx)
const char *deviceId();

} // namespace RwProtocol

