#include "nrf24_jam_detect.h"
#include "nrf24_radio.h"
#include "../../core/protocol/protocol.h"
#include "../../core/spi_bus.h"

bool Nrf24JamDetect::start(uint8_t thresholdPct) {
    _thresholdPct = thresholdPct;
    if (!Nrf24Radio::isInitialized() && !Nrf24Radio::init()) return false;
    _streak = 0;
    _lastTickMs = 0;
    _active = true;
    return true;
}

void Nrf24JamDetect::stop() {
    _active = false;
    _streak = 0;
}

void Nrf24JamDetect::tick() {
    if (!_active || !Nrf24Radio::isInitialized()) return;
    if (millis() - _lastTickMs < 250) return;
    _lastTickMs = millis();

    RF24 *radio = Nrf24Radio::radio();
    SpiLockGuard guard(20);
    if (!guard.locked() || !radio) return;

    uint8_t hits = 0;
    SpiBus::selectNRF24();
    for (uint8_t ch = 0; ch < 80; ++ch) {
        radio->setChannel(ch);
        radio->startListening();
        delayMicroseconds(128);
        radio->stopListening();
        if (radio->testRPD()) hits++;
    }
    SpiBus::deselectAll();

    const uint8_t pct = static_cast<uint8_t>((hits * 100U) / 80U);
    if (pct >= _thresholdPct) {
        if (++_streak >= 3) {
            JsonDocument ev;
            ev["ev"] = "nrf24_jam_alert";
            ev["rpd_pct"] = pct;
            ev["hits"] = hits;
            RwProtocol::emitEvent(ev);
            _streak = 0;
        }
    } else {
        _streak = 0;
    }
}

