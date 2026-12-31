#include "module_mgr.h"
#include "spi_bus.h"

#if MOD_IR
#include "../modules/ir/ir_module.h"
#endif
#if MOD_CC1101
#include "../modules/cc1101/cc1101_module.h"
#endif
#if MOD_NRF24
#include "../modules/nrf24/nrf24_module.h"
#endif
#if MOD_WIFI
#include "../modules/wifi/wifi_module.h"
#endif
#if MOD_BLE
#include "../modules/ble/ble_module.h"
#endif

ModuleManager &ModuleManager::instance() {
    static ModuleManager mgr;
    return mgr;
}

void ModuleManager::registerModule(IModule *mod) {
    if (!mod) return;
    _modules.push_back(mod);
}

void ModuleManager::setupAll() {
#if MOD_IR
    static IrModule irMod;
    registerModule(&irMod);
#endif
#if MOD_CC1101
    static Cc1101Module ccMod;
    registerModule(&ccMod);
#endif
#if MOD_NRF24
    static Nrf24Module nrfMod;
    registerModule(&nrfMod);
#endif
#if MOD_WIFI
    static WifiModule wifiMod;
    registerModule(&wifiMod);
#endif
#if MOD_BLE
    static BleModule bleMod;
    registerModule(&bleMod);
#endif

    for (IModule *m : _modules) {
        m->setup();
    }
}

void ModuleManager::stopAll() {
    for (IModule *m : _modules) {
        m->stop();
    }
    SpiBus::deselectAll();
}

void ModuleManager::tickAll() {
    for (IModule *m : _modules) {
        if (m->isActive()) {
            m->tick();
        }
    }
}

void ModuleManager::prepareExclusive(IModule *target) {
    for (IModule *m : _modules) {
        if (m != target && m->isActive()) {
            m->stop();
        }
    }
    SpiBus::deselectAll();
}

bool ModuleManager::dispatch(
    uint8_t frameId,
    const char *cmd,
    JsonObjectConst args,
    JsonDocument &reply
) {
    if (!cmd) return false;
    for (IModule *m : _modules) {
        const char *prefix = m->cmdPrefix();
        if (prefix && strncmp(cmd, prefix, strlen(prefix)) == 0) {
            return m->handleCommand(frameId, cmd, args, reply);
        }
    }
    return false;
}

void ModuleManager::fillCapabilities(JsonArray &caps) const {
    for (IModule *m : _modules) {
        m->appendCapabilities(caps);
    }
}

const char *ModuleManager::activeModuleId() const {
    for (IModule *m : _modules) {
        if (m->isActive()) return m->id();
    }
    return "idle";
}

