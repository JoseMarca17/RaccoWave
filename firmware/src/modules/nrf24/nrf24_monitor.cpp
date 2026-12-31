#include "nrf24_monitor.h"
#include "nrf24_radio.h"
#include "../../core/protocol/protocol.h"
#include "../../core/spi_bus.h"

bool Nrf24Monitor::start(uint8_t channel, uint16_t bucketMs) {
    _channel = channel > 125 ? 125 : channel;
    _bucketMs = bucketMs;
    if (!Nrf24Radio::isInitialized() && !Nrf24Radio::init()) return false;
    _samples = _rpdHits = _carrierHits = _bucketIdx = 0;
    _bucketStartMs = millis();
    _active = true;
    return true;
}

void Nrf24Monitor::stop() {
    _active = false;
}

void Nrf24Monitor::tick() {
    if (!_active || !Nrf24Radio::isInitialized()) return;
    RF24 *radio = Nrf24Radio::radio();
    SpiLockGuard guard(10);
    if (!guard.locked() || !radio) return;

    SpiBus::selectNRF24();
    radio->setChannel(_channel);
    radio->startListening();
    delayMicroseconds(128);
    radio->stopListening();
    const bool rpd = radio->testRPD();
    const bool carrier = radio->testCarrier();
    SpiBus::deselectAll();

    _samples++;
    if (rpd) _rpdHits++;
    if (carrier) _carrierHits++;

    if (millis() - _bucketStartMs >= _bucketMs) {
        JsonDocument ev;
        ev["ev"] = "nrf24_monitor";
        ev["channel"] = _channel;
        ev["bucket"] = _bucketIdx++;
        ev["bucket_ms"] = _bucketMs;
        ev["samples"] = _samples;
        ev["rpd_hits"] = _rpdHits;
        ev["carrier_hits"] = _carrierHits;
        ev["rpd_pct"] = _samples > 0 ? (100.0 * _rpdHits / _samples) : 0.0;
        RwProtocol::emitEvent(ev);

        _samples = _rpdHits = _carrierHits = 0;
        _bucketStartMs = millis();
    }
}

