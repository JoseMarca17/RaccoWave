#pragma once

#include "module.h"
#include <vector>

class ModuleManager {
public:
    static ModuleManager &instance();

    void registerModule(IModule *mod);
    void setupAll();
    void stopAll();
    void tickAll();

    // Stops any other active module before activating `mod` (keeps RAM/SPI safe
    // on classic ESP32 without PSRAM).
    void prepareExclusive(IModule *target);

    bool dispatch(uint8_t frameId, const char *cmd, JsonObjectConst args, JsonDocument &reply);
    void fillCapabilities(JsonArray &caps) const;
    const char *activeModuleId() const;

private:
    ModuleManager() = default;
    std::vector<IModule *> _modules;
};

