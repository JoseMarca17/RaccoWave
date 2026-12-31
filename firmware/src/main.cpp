#include <Arduino.h>
#include "core/module_mgr.h"
#include "core/protocol/protocol.h"
#include "core/spi_bus.h"

void setup() {
    SpiBus::begin();
    RwProtocol::begin(115200);
    ModuleManager::instance().setupAll();
}

void loop() {
    RwProtocol::poll();
    ModuleManager::instance().tickAll();
    // Yield cleanly so background tasks (Wi-Fi/BLE/RTOS idle) stay responsive.
    vTaskDelay(pdMS_TO_TICKS(1));
}

