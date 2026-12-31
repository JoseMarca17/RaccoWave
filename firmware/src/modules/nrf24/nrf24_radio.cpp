#include "nrf24_radio.h"
#include "../../core/config_pins.h"
#include "../../core/spi_bus.h"

namespace Nrf24Radio {

namespace {
RF24 *s_radio = nullptr;
bool s_initialized = false;
} // namespace

void setup() {
    pinMode(PIN_NRF24_CSN, OUTPUT);
    digitalWrite(PIN_NRF24_CSN, HIGH);
    pinMode(PIN_NRF24_CE, OUTPUT);
    digitalWrite(PIN_NRF24_CE, LOW);
}

bool init() {
    SpiLockGuard guard;
    if (!guard.locked()) return false;

    SpiBus::deselectAll();
    delay(5);

    if (!s_radio) {
        s_radio = new RF24(PIN_NRF24_CE, PIN_NRF24_CSN);
    }

    s_initialized = s_radio->begin(SpiBus::instance(), PIN_NRF24_CE, PIN_NRF24_CSN);
    if (s_initialized) {
        // Exact passive RPD sweep defaults from Bruce nrf_spectrum.cpp
        s_radio->setAutoAck(false);
        s_radio->disableCRC();
        s_radio->setAddressWidth(2);
        const uint8_t noiseAddr[][2] = {
            {0x55, 0x55}, {0xAA, 0xAA}, {0xA0, 0xAA},
            {0xAB, 0xAA}, {0xAC, 0xAA}, {0xAD, 0xAA},
        };
        for (uint8_t i = 0; i < 6; ++i) {
            s_radio->openReadingPipe(i, noiseAddr[i]);
        }
        s_radio->setDataRate(RF24_1MBPS);
        s_radio->stopListening();
    }
    SpiBus::deselectAll();
    return s_initialized;
}

void stopListening() {
    if (s_initialized && s_radio) {
        SpiLockGuard guard;
        if (guard.locked()) {
            SpiBus::selectNRF24();
            s_radio->stopListening();
            SpiBus::deselectAll();
        }
    }
    digitalWrite(PIN_NRF24_CE, LOW);
}

bool isInitialized() { return s_initialized; }
RF24 *radio() { return s_radio; }

} // namespace Nrf24Radio

