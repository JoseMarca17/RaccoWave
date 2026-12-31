#include "cc1101_radio.h"
#include "../../core/config_pins.h"
#include "../../core/spi_bus.h"
#include <ELECHOUSE_CC1101_SRC_DRV.h>

namespace Cc1101Radio {

namespace {
bool s_initialized = false;
uint8_t s_version = 0;

// Exact interpolation helper from Bruce firmware/src/modules/rf/rf_utils.cpp
uint8_t interpolateFsctrl0(float frequency, float minFreq, float maxFreq, uint8_t minVal, uint8_t maxVal) {
    if (frequency <= minFreq) return minVal;
    if (frequency >= maxFreq) return maxVal;
    const float ratio = (frequency - minFreq) / (maxFreq - minFreq);
    return static_cast<uint8_t>(minVal + (ratio * static_cast<float>(maxVal - minVal)) + 0.5f);
}
} // namespace

void setup() {
    pinMode(PIN_CC1101_GDO0, INPUT);
}

void waitForIdle() {
    const uint32_t start = millis();
    while ((ELECHOUSE_cc1101.SpiReadStatus(CC1101_MARCSTATE) & 0x1F) != 0x01) {
        if (millis() - start > 20) break;
        delay(1);
    }
}

void applyPreciseCalibration(float frequency, bool isTx) {
    uint8_t fsctrl0 = 0x00;
    bool highVco = true;

    if (frequency >= 280.0f && frequency <= 348.0f) {
        fsctrl0 = interpolateFsctrl0(frequency, 280.0f, 348.0f, 24, 28);
        highVco = frequency >= 322.88f;
    } else if (frequency >= 387.0f && frequency <= 464.0f) {
        fsctrl0 = interpolateFsctrl0(frequency, 387.0f, 464.0f, 31, 38);
        highVco = frequency >= 430.50f;
    } else if (frequency >= 779.0f && frequency <= 899.99f) {
        fsctrl0 = interpolateFsctrl0(frequency, 779.0f, 899.99f, 65, 76);
        highVco = frequency >= 861.0f;
    } else if (frequency >= 900.0f && frequency <= 928.0f) {
        fsctrl0 = interpolateFsctrl0(frequency, 900.0f, 928.0f, 77, 79);
        highVco = true;
    } else {
        return;
    }

    const uint8_t test0 = highVco ? 0x09 : 0x0B;
    ELECHOUSE_cc1101.SpiWriteReg(CC1101_FSCTRL0, fsctrl0);
    ELECHOUSE_cc1101.SpiWriteReg(CC1101_TEST0, test0);
    if (isTx) {
        ELECHOUSE_cc1101.SpiWriteReg(CC1101_FREND0, 0x11);
        ELECHOUSE_cc1101.setPA(12);
    } else {
        ELECHOUSE_cc1101.SpiWriteReg(CC1101_FREND1, 0xB6);
    }
    ELECHOUSE_cc1101.SpiStrobe(CC1101_SCAL);
    waitForIdle();

    if (highVco) {
        const uint8_t fscal2 = ELECHOUSE_cc1101.SpiReadReg(CC1101_FSCAL2);
        if (fscal2 < 0x20) {
            ELECHOUSE_cc1101.SpiWriteReg(CC1101_FSCAL2, fscal2 + 0x20);
            ELECHOUSE_cc1101.SpiStrobe(CC1101_SCAL);
            waitForIdle();
        }
    }
}

void applyFixedFreqOokPreset(bool isTx) {
    ELECHOUSE_cc1101.SpiWriteReg(CC1101_FSCTRL1, 0x06);
    ELECHOUSE_cc1101.SpiWriteReg(CC1101_MDMCFG0, 0x00);
    ELECHOUSE_cc1101.SpiWriteReg(CC1101_MDMCFG1, 0x00);
    ELECHOUSE_cc1101.SpiWriteReg(CC1101_MDMCFG2, 0x30);
    ELECHOUSE_cc1101.SpiWriteReg(CC1101_MDMCFG3, 0x32);
    ELECHOUSE_cc1101.SpiWriteReg(CC1101_MDMCFG4, 0x67);
    ELECHOUSE_cc1101.SpiWriteReg(CC1101_MCSM0, 0x18);
    ELECHOUSE_cc1101.SpiWriteReg(CC1101_FOCCFG, 0x18);
    ELECHOUSE_cc1101.SpiWriteReg(CC1101_FREND0, 0x11);
    if (isTx) {
        ELECHOUSE_cc1101.SpiWriteReg(CC1101_FIFOTHR, 0x47);
        ELECHOUSE_cc1101.setPA(12);
    } else {
        ELECHOUSE_cc1101.SpiWriteReg(CC1101_FIFOTHR, 0x07);
        ELECHOUSE_cc1101.SpiWriteReg(CC1101_AGCCTRL0, 0x40);
        ELECHOUSE_cc1101.SpiWriteReg(CC1101_AGCCTRL1, 0x01);
        ELECHOUSE_cc1101.SpiWriteReg(CC1101_AGCCTRL2, 0xC7);
        ELECHOUSE_cc1101.SpiWriteReg(CC1101_FREND1, 0xB6);
    }
}

bool init(float freqMhz, bool isTx) {
    SpiLockGuard guard;
    if (!guard.locked()) return false;

    SpiBus::selectCC1101();
    ELECHOUSE_cc1101.setSpiPin(PIN_SPI_SCK, PIN_SPI_MISO, PIN_SPI_MOSI, PIN_CC1101_CSN);
    ELECHOUSE_cc1101.setGDO0(PIN_CC1101_GDO0);
    ELECHOUSE_cc1101.Init();
    s_version = ELECHOUSE_cc1101.SpiReadStatus(CC1101_VERSION);
    s_initialized = (s_version != 0x00 && s_version != 0xFF);
    if (s_initialized) {
        ELECHOUSE_cc1101.setMHZ(freqMhz);
        applyPreciseCalibration(freqMhz, isTx);
        ELECHOUSE_cc1101.setRxBW(200);
        if (!isTx) ELECHOUSE_cc1101.SetRx();
    }
    SpiBus::deselectAll();
    return s_initialized;
}

void setIdle() {
    if (!s_initialized) return;
    SpiLockGuard guard;
    if (!guard.locked()) return;
    SpiBus::selectCC1101();
    ELECHOUSE_cc1101.setSidle();
    SpiBus::deselectAll();
}

bool isInitialized() { return s_initialized; }
uint8_t version() { return s_version; }

} // namespace Cc1101Radio

