#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>

// Drop-in module interface for RaccoWave.
// Adding a new module = create src/modules/<name>/, implement IModule, register
// it behind a -DMOD_<NAME>=1 flag in module_mgr.cpp. No protocol changes needed.
class IModule {
public:
    virtual ~IModule() = default;

    // Short module ID (e.g. "ir", "cc1101", "nrf24", "wifi", "ble")
    virtual const char *id() const = 0;

    // Command prefix routed to this module (e.g. "IR_", "CC1101_")
    virtual const char *cmdPrefix() const = 0;

    // Append capability strings reported in STATUS.caps[]
    virtual void appendCapabilities(JsonArray &caps) const = 0;

    // Called once on boot (lightweight; avoid claiming radios permanently).
    virtual void setup() {}

    // Called when the module stops or STOP_ALL is received.
    virtual void stop() {}

    // Handle a JSON command matching cmdPrefix().
    // Return true if handled (reply must be populated or already sent).
    virtual bool handleCommand(
        uint8_t frameId,
        const char *cmd,
        JsonObjectConst args,
        JsonDocument &reply
    ) = 0;

    // Non-blocking cooperative tick called from loop().
    virtual void tick() {}

    // True while streaming/listening/scanning.
    virtual bool isActive() const { return false; }
};

