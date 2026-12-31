#pragma once

#include <Arduino.h>

// Read-only GATT service/characteristic inspector.
namespace BleGatt {

int inspect(const char *mac, uint8_t addrType);

} // namespace BleGatt

