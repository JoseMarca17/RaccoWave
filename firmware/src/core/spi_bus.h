#pragma once

#include <Arduino.h>
#include <SPI.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

// Shared VSPI bus arbitration for CC1101 + NRF24L01.
// Always de-asserts the other radio's CSN (and NRF24 CE LOW when using CC1101).
class SpiBus {
public:
    static void begin();
    static SPIClass *instance();

    static bool lock(uint32_t timeoutMs = 100);
    static void unlock();

    // Put both external SPI radios into an unselected safe state.
    static void deselectAll();
    static void selectCC1101();
    static void selectNRF24();

private:
    static SemaphoreHandle_t _mutex;
    static bool _initialized;
};

// RAII guard for SpiBus
class SpiLockGuard {
public:
    explicit SpiLockGuard(uint32_t timeoutMs = 100) : _locked(SpiBus::lock(timeoutMs)) {}
    ~SpiLockGuard() {
        if (_locked) SpiBus::unlock();
    }
    bool locked() const { return _locked; }
    SpiLockGuard(const SpiLockGuard &) = delete;
    SpiLockGuard &operator=(const SpiLockGuard &) = delete;

private:
    bool _locked;
};

