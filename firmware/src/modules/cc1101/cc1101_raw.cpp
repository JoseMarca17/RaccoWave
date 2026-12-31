#include "cc1101_raw.h"
#include "cc1101_radio.h"
#include "../../core/config_pins.h"
#include "../../core/protocol/protocol.h"
#include "../../core/spi_bus.h"
#include <ELECHOUSE_CC1101_SRC_DRV.h>

namespace {
static constexpr size_t RAW_MAX_PULSES = 256;
volatile int32_t s_rawPulses[RAW_MAX_PULSES];
volatile size_t s_rawCount = 0;
volatile uint32_t s_lastEdgeUs = 0;
volatile bool s_rawArmed = false;

void IRAM_ATTR onGdo0Change() {
    if (!s_rawArmed) return;
    const uint32_t now = micros();
    const uint32_t dur = now - s_lastEdgeUs;
    s_lastEdgeUs = now;
    if (dur < 50 || dur > 50000) return;
    const size_t idx = s_rawCount;
    if (idx < RAW_MAX_PULSES) {
        const int level = digitalRead(PIN_CC1101_GDO0);
        s_rawPulses[idx] = level ? -static_cast<int32_t>(dur) : static_cast<int32_t>(dur);
        s_rawCount = idx + 1;
    }
}
} // namespace

bool Cc1101Raw::startRx(float freqMhz) {
    _freqMhz = freqMhz;
    if (!Cc1101Radio::init(_freqMhz, false)) return false;

    SpiLockGuard guard;
    if (!guard.locked()) return false;
    SpiBus::selectCC1101();
    Cc1101Radio::applyFixedFreqOokPreset(false);
    ELECHOUSE_cc1101.SetRx();
    SpiBus::deselectAll();

    pinMode(PIN_CC1101_GDO0, INPUT);
    s_rawCount = 0;
    s_lastEdgeUs = micros();
    s_rawArmed = true;
    attachInterrupt(digitalPinToInterrupt(PIN_CC1101_GDO0), onGdo0Change, CHANGE);
    _rxActive = true;
    _lastTickMs = millis();
    return true;
}

void Cc1101Raw::stopRx() {
    if (!_rxActive) return;
    s_rawArmed = false;
    detachInterrupt(digitalPinToInterrupt(PIN_CC1101_GDO0));
    _rxActive = false;
}

void Cc1101Raw::tickRx() {
    if (!_rxActive || (millis() - _lastTickMs < 200)) return;
    _lastTickMs = millis();

    const size_t count = s_rawCount;
    if (count < 16) return;

    s_rawArmed = false;
    const size_t sendCount = count > RAW_MAX_PULSES ? RAW_MAX_PULSES : count;
    JsonDocument ev;
    ev["ev"] = "cc1101_raw";
    ev["freq_mhz"] = _freqMhz;
    ev["count"] = sendCount;
    JsonArray arr = ev["timings"].to<JsonArray>();
    for (size_t i = 0; i < sendCount; ++i) arr.add(s_rawPulses[i]);
    s_rawCount = 0;
    s_lastEdgeUs = micros();
    s_rawArmed = true;
    RwProtocol::emitEvent(ev);
}

bool Cc1101Raw::replayTx(float freqMhz, JsonArrayConst timings, uint8_t repeat) {
    if (!Cc1101Radio::init(freqMhz, true)) return false;

    SpiLockGuard guard;
    if (!guard.locked()) return false;
    SpiBus::selectCC1101();
    Cc1101Radio::applyFixedFreqOokPreset(true);
    ELECHOUSE_cc1101.SetTx();
    pinMode(PIN_CC1101_GDO0, OUTPUT);
    digitalWrite(PIN_CC1101_GDO0, LOW);

    const uint8_t reps = repeat > 5 ? 5 : (repeat == 0 ? 1 : repeat);
    const size_t n = timings.size();
    for (uint8_t r = 0; r < reps; ++r) {
        for (size_t i = 0; i < n; ++i) {
            const int32_t t = timings[i].as<int32_t>();
            const uint32_t dur = static_cast<uint32_t>(t < 0 ? -t : t);
            digitalWrite(PIN_CC1101_GDO0, t >= 0 ? HIGH : LOW);
            delayMicroseconds(dur > 50000 ? 50000 : dur);
        }
        digitalWrite(PIN_CC1101_GDO0, LOW);
    }
    pinMode(PIN_CC1101_GDO0, INPUT);
    ELECHOUSE_cc1101.setSidle();
    SpiBus::deselectAll();
    return true;
}

