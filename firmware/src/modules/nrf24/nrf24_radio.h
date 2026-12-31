#pragma once

#include <Arduino.h>
#include <RF24.h>

// Shared NRF24L01 hardware control (safe CS/CE init adapted from Bruce nrf_common.cpp).
namespace Nrf24Radio {

void setup();
bool init();
void stopListening();
bool isInitialized();
RF24 *radio();

} // namespace Nrf24Radio

