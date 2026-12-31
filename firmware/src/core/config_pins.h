#pragma once

#include <Arduino.h>

// ============================================================================
// RaccoWave — Classic ESP32 (4 MB Flash, NO PSRAM) Clean Pin Map
// Avoids flash pins (6-11), UART0 (1/3), and strapping pins (0, 2, 5, 12, 15).
// ============================================================================

// Shared VSPI Bus (CC1101 + NRF24L01)
static constexpr int PIN_SPI_SCK  = 18;
static constexpr int PIN_SPI_MISO = 19;
static constexpr int PIN_SPI_MOSI = 23;

// CC1101 (Sub-GHz transceiver)
static constexpr int PIN_CC1101_CSN  = 27;  // Active LOW (10k pull-up recommended)
static constexpr int PIN_CC1101_GDO0 = 26;  // Bidirectional, RMT/ISR capable
static constexpr int PIN_CC1101_GDO2 = 35;  // Optional input-only

// NRF24L01 (2.4 GHz transceiver)
static constexpr int PIN_NRF24_CSN = 25;    // Active LOW (10k pull-up recommended)
static constexpr int PIN_NRF24_CE  = 16;    // Keep LOW when idle or using CC1101

// Infrared (TX via transistor driver, RX via demodulated receiver)
static constexpr int PIN_IR_TX = 17;        // Use GPIO 13 if porting to PSRAM board
static constexpr int PIN_IR_RX = 32;        // Supports internal pull-up

// Free spare GPIOs for future drop-in modules: 13, 14, 21, 22, 33, 34, 36, 39
// (GPIO 21 / 22 remain free for future I2C peripherals.)

