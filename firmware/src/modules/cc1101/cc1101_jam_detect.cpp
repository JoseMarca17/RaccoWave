#include "cc1101_jam_detect.h"
#include "cc1101_radio.h"
#include "../../core/protocol/protocol.h"
#include "../../core/spi_bus.h"
#include <ELECHOUSE_CC1101_SRC_DRV.h>

bool Cc1101JamDetect::start(float freqMhz, float thresholdDb) {
    _freqMhz = freqMhz;
    _thresholdDb = thresholdDb;
    if (!Cc1101Radio::init(_freqMhz, false)) return false;
    _baselineDbm = -95.0f;
    _streak = 0;
    _lastTickMs = 0;
    _active = true;
    return true;
}

void Cc1101JamDetect::stop() {
    _active = false;
    _streak = 0;
}

void Cc1101JamDetect::tick() {
    if (!_active || (millis() - _lastTickMs < 250)) return;
    _lastTickMs = millis();

    SpiLockGuard guard(20);
    if (!guard.locked()) return;

    SpiBus::selectCC1101();
    const int rssi = ELECHOUSE_cc1101.getRssi();
    SpiBus::deselectAll();

    const float delta = static_cast<float>(rssi) - _baselineDbm;
    if (delta >= _thresholdDb) {
        if (++_streak >= 3) {
            JsonDocument ev;
            ev["ev"] = "cc1101_jam_alert";
            ev["freq_mhz"] = _freqMhz;
            ev["rssi_dbm"] = rssi;
            ev["baseline_dbm"] = _baselineDbm;
            ev["delta_db"] = delta;
            RwProtocol::emitEvent(ev);
            _streak = 0;
        }
    } else {
        _streak = 0;
        _baselineDbm = _baselineDbm * 0.9f + static_cast<float>(rssi) * 0.1f;
    }
}

