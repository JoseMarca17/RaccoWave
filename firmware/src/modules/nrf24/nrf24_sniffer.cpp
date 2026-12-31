#include "nrf24_sniffer.h"
#include "nrf24_radio.h"
#include "../../core/protocol/protocol.h"
#include "../../core/spi_bus.h"

static bool parseHexAddr5(const char *hex, uint8_t out[5]) {
    if (!hex || strlen(hex) < 10) return false;
    for (int i = 0; i < 5; ++i) {
        char pair[3] = {hex[i * 2], hex[i * 2 + 1], '\0'};
        char *end = nullptr;
        long val = strtol(pair, &end, 16);
        if (end != pair + 2) return false;
        out[i] = static_cast<uint8_t>(val);
    }
    return true;
}

bool Nrf24Sniffer::start(uint8_t channel, const char *rate, const char *addrHex, uint8_t payloadSize) {
    _channel = channel > 125 ? 125 : channel;
    _payloadSize = (payloadSize >= 1 && payloadSize <= 32) ? payloadSize : 32;
    if (!Nrf24Radio::isInitialized() && !Nrf24Radio::init()) return false;

    uint8_t addr[5] = {0xE7, 0xE7, 0xE7, 0xE7, 0xE7};
    parseHexAddr5(addrHex, addr);

    RF24 *radio = Nrf24Radio::radio();
    SpiLockGuard guard;
    if (!guard.locked() || !radio) return false;

    SpiBus::selectNRF24();
    radio->setAutoAck(false);
    radio->disableCRC();
    radio->setAddressWidth(5);
    radio->setChannel(_channel);
    if (rate && strcasecmp(rate, "250k") == 0) radio->setDataRate(RF24_250KBPS);
    else if (rate && strcasecmp(rate, "2m") == 0) radio->setDataRate(RF24_2MBPS);
    else radio->setDataRate(RF24_1MBPS);
    radio->setPayloadSize(_payloadSize);
    radio->openReadingPipe(1, addr);
    radio->startListening();
    SpiBus::deselectAll();

    _pktCounter = 0;
    _active = true;
    return true;
}

void Nrf24Sniffer::stop() {
    _active = false;
}

void Nrf24Sniffer::tick() {
    if (!_active || !Nrf24Radio::isInitialized()) return;
    RF24 *radio = Nrf24Radio::radio();
    SpiLockGuard guard(10);
    if (!guard.locked() || !radio) return;

    uint8_t buf[32] = {0};
    uint8_t pipe = 0;
    bool got = false;
    bool rpd = false;

    SpiBus::selectNRF24();
    if (radio->available(&pipe)) {
        radio->read(buf, _payloadSize);
        rpd = radio->testRPD();
        got = true;
    }
    SpiBus::deselectAll();

    if (!got) return;
    char hexBuf[65];
    for (uint8_t i = 0; i < _payloadSize; ++i) {
        snprintf(hexBuf + i * 2, 3, "%02X", buf[i]);
    }
    hexBuf[_payloadSize * 2] = '\0';

    JsonDocument ev;
    ev["ev"] = "nrf24_pkt";
    ev["counter"] = ++_pktCounter;
    ev["channel"] = _channel;
    ev["pipe"] = pipe;
    ev["len"] = _payloadSize;
    ev["rpd"] = rpd;
    ev["hex"] = hexBuf;
    RwProtocol::emitEvent(ev);
}

