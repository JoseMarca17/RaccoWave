#include "spi_bus.h"
#include "config_pins.h"

SemaphoreHandle_t SpiBus::_mutex = nullptr;
bool SpiBus::_initialized = false;

void SpiBus::begin() {
    if (_initialized) return;

    // Pre-configure chip selects and CE BEFORE starting SPI so neither radio
    // drives MISO or enters TX/RX spuriously during boot.
    pinMode(PIN_CC1101_CSN, OUTPUT);
    digitalWrite(PIN_CC1101_CSN, HIGH);

    pinMode(PIN_NRF24_CSN, OUTPUT);
    digitalWrite(PIN_NRF24_CSN, HIGH);

    pinMode(PIN_NRF24_CE, OUTPUT);
    digitalWrite(PIN_NRF24_CE, LOW);

    _mutex = xSemaphoreCreateMutex();
    SPI.begin(PIN_SPI_SCK, PIN_SPI_MISO, PIN_SPI_MOSI);
    _initialized = true;
}

SPIClass *SpiBus::instance() {
    if (!_initialized) begin();
    return &SPI;
}

bool SpiBus::lock(uint32_t timeoutMs) {
    if (!_initialized) begin();
    if (!_mutex) return false;
    return xSemaphoreTake(_mutex, pdMS_TO_TICKS(timeoutMs)) == pdTRUE;
}

void SpiBus::unlock() {
    if (_mutex) xSemaphoreGive(_mutex);
}

void SpiBus::deselectAll() {
    digitalWrite(PIN_CC1101_CSN, HIGH);
    digitalWrite(PIN_NRF24_CSN, HIGH);
    digitalWrite(PIN_NRF24_CE, LOW);
}

void SpiBus::selectCC1101() {
    digitalWrite(PIN_NRF24_CE, LOW);
    digitalWrite(PIN_NRF24_CSN, HIGH);
    digitalWrite(PIN_CC1101_CSN, LOW);
}

void SpiBus::selectNRF24() {
    digitalWrite(PIN_CC1101_CSN, HIGH);
    digitalWrite(PIN_NRF24_CSN, LOW);
}

