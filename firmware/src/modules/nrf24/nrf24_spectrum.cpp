#include "nrf24_spectrum.h"
#include "nrf24_radio.h"
#include "../../core/config_pins.h"
#include "../../core/protocol/frame_codec.h"
#include "../../core/protocol/protocol.h"
#include "../../core/spi_bus.h"

static constexpr uint8_t NRF_FULL_SCALE = 125;

bool Nrf24Spectrum::start(uint8_t chStart, uint8_t chEnd, uint16_t frameMs, bool binary) {
    if (chStart > 125) chStart = 125;
    if (chEnd > 125) chEnd = 125;
    if (chEnd < chStart) {
        const uint8_t t = chStart;
        chStart = chEnd;
        chEnd = t;
    }
    _chStart = chStart;
    _chCount = chEnd - chStart + 1;
    _frameIntervalMs = frameMs;
    _binary = binary;

    if (!Nrf24Radio::isInitialized() && !Nrf24Radio::init()) return false;
    memset(_levels, 0, sizeof(_levels));
    _lastTickMs = 0;
    _active = true;
    return true;
}

void Nrf24Spectrum::stop() {
    _active = false;
}

void Nrf24Spectrum::tick() {
    if (!_active || !Nrf24Radio::isInitialized()) return;
    if (millis() - _lastTickMs < _frameIntervalMs) return;
    _lastTickMs = millis();

    RF24 *radio = Nrf24Radio::radio();
    SpiLockGuard guard(20);
    if (!guard.locked() || !radio) return;

    uint8_t activeChannels = 0;
    uint8_t peakCh = _chStart;
    uint8_t peakVal = 0;

    SpiBus::selectNRF24();
    digitalWrite(PIN_NRF24_CE, LOW);
    for (uint8_t i = 0; i < _chCount; ++i) {
        const uint8_t ch = _chStart + i;
        radio->setChannel(ch);
        radio->startListening();
        delayMicroseconds(128);
        radio->stopListening();

        const int rpd = radio->testRPD() ? 1 : 0;
        _levels[i] = static_cast<uint8_t>((_levels[i] * 3 + rpd * NRF_FULL_SCALE) / 4);
        if (_levels[i] > 0) activeChannels++;
        if (_levels[i] > peakVal) {
            peakVal = _levels[i];
            peakCh = ch;
        }
    }
    SpiBus::deselectAll();

    const uint16_t seq = _seq++;
    if (_binary) {
        uint8_t pkt[5 + 126];
        pkt[0] = static_cast<uint8_t>(RwFrame::StreamSubType::NRF24_SPECTRUM);
        pkt[1] = static_cast<uint8_t>(seq & 0xFF);
        pkt[2] = static_cast<uint8_t>((seq >> 8) & 0xFF);
        pkt[3] = _chStart;
        pkt[4] = _chCount;
        memcpy(pkt + 5, _levels, _chCount);
        RwFrame::send(RwFrame::Type::BIN_STREAM, static_cast<uint8_t>(seq & 0xFF), pkt, 5 + _chCount);
    } else {
        JsonDocument ev;
        ev["ev"] = "nrf24_spec";
        ev["seq"] = seq;
        ev["active_channels"] = activeChannels;
        ev["peak_channel"] = peakCh;
        JsonArray arr = ev["levels"].to<JsonArray>();
        for (uint8_t i = 0; i < _chCount; ++i) arr.add(_levels[i]);
        RwProtocol::emitEvent(ev);
    }
}

