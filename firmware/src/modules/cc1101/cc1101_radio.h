#pragma once

#include <Arduino.h>

// Shared CC1101 hardware control, calibration & OOK presets (adapted from Bruce rf_utils.cpp).
namespace Cc1101Radio {

void setup();
bool init(float freqMhz, bool isTx = false);
void setIdle();
void applyPreciseCalibration(float frequency, bool isTx);
void applyFixedFreqOokPreset(bool isTx);
void waitForIdle();

bool isInitialized();
uint8_t version();

} // namespace Cc1101Radio

