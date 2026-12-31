#include "cc1101_spectrum.h"
#include "cc1101_radio.h"
#include "../../core/protocol/frame_codec.h"
#include "../../core/protocol/protocol.h"
#include "../../core/spi_bus.h"
#include <ELECHOUSE_CC1101_SRC_DRV.h>

bool Cc1101Spectrum::start(float startMhz, float endMhz, uint8_t bins, uint16_t settleMs, uint16_t frameMs, bool binary) {
    _startMhz = startMhz;
    _endMhz = endMhz;
    if (_endMhz < _startMhz) {
        const float tmp = _startMhz;
        _startMhz = _endMhz;
        _endMhz = tmp;
    }
    _bins = bins < 8 ? 8 : (bins > 128 ? 128 : bins);
    _settleMs = settleMs;
    _frameIntervalMs = frameMs;
    _binary = binary;

    if (!Cc1101Radio::isInitialized() && !Cc1101Radio::init(_startMhz, false)) {
        return false;
    }
    _active = true;
    _lastTickMs = 0;
    return true;
}

void Cc1101Spectrum::stop() {
    _active = false;
}

void Cc1101Spectrum::tick() {
    if (!_active || !Cc1101Radio::isInitialized()) return;
    if (millis() - _lastTickMs < _frameIntervalMs) return;
    _lastTickMs = millis();

    SpiLockGuard guard(20);
    if (!guard.locked()) return;

    int8_t rssiBuf[128];
    int peakRssi = -128;
    uint8_t peakBin = 0;
    int32_t rssiSum = 0;

    const float span = _endMhz - _startMhz;
    const float stepMhz = (_bins > 1) ? (span / static_cast<float>(_bins - 1)) : 0.0f;

    SpiBus::selectCC1101();
    ELECHOUSE_cc1101.setRxBW(200);
    ELECHOUSE_cc1101.SetRx();
    for (uint8_t b = 0; b < _bins; ++b) {
        const float f = _startMhz + stepMhz * static_cast<float>(b);
        ELECHOUSE_cc1101.setMHZ(f);
        delay(_settleMs);
        int rssi = ELECHOUSE_cc1101.getRssi();
        if (rssi < -128) rssi = -128;
        if (rssi > 0) rssi = 0;
        rssiBuf[b] = static_cast<int8_t>(rssi);
        rssiSum += rssi;
        if (rssi > peakRssi) {
            peakRssi = rssi;
            peakBin = b;
        }
    }
    SpiBus::deselectAll();

    const uint16_t seq = _seq++;
    if (_binary) {
        uint8_t pkt[12 + 128];
        const uint32_t startKhz = static_cast<uint32_t>(_startMhz * 1000.0f);
        const uint32_t stepKhz = static_cast<uint32_t>(stepMhz * 1000.0f);
        pkt[0] = static_cast<uint8_t>(RwFrame::StreamSubType::CC1101_SPECTRUM);
        pkt[1] = static_cast<uint8_t>(seq & 0xFF);
        pkt[2] = static_cast<uint8_t>((seq >> 8) & 0xFF);
        memcpy(pkt + 3, &startKhz, 4);
        memcpy(pkt + 7, &stepKhz, 4);
        pkt[11] = _bins;
        memcpy(pkt + 12, rssiBuf, _bins);
        RwFrame::send(RwFrame::Type::BIN_STREAM, static_cast<uint8_t>(seq & 0xFF), pkt, 12 + _bins);
    } else {
        JsonDocument ev;
        ev["ev"] = "cc1101_spec";
        ev["seq"] = seq;
        ev["start_mhz"] = _startMhz;
        ev["end_mhz"] = _endMhz;
        ev["peak_bin"] = peakBin;
        ev["peak_freq_mhz"] = _startMhz + stepMhz * peakBin;
        ev["peak_rssi_dbm"] = peakRssi;
        ev["noise_floor_dbm"] = rssiSum / _bins;
        JsonArray arr = ev["rssi_dbm"].to<JsonArray>();
        for (uint8_t b = 0; b < _bins; ++b) arr.add(rssiBuf[b]);
        RwProtocol::emitEvent(ev);
    }
}

