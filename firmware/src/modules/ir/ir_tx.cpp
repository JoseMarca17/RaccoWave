#include "ir_tx.h"
#include "../../core/config_pins.h"

void IrTx::setup() {
    pinMode(PIN_IR_TX, OUTPUT);
    digitalWrite(PIN_IR_TX, LOW);
}

void IrTx::off() {
    digitalWrite(PIN_IR_TX, LOW);
}

void IrTx::ensureInit() {
    if (!_send) {
        _send = new IRsend(PIN_IR_TX);
        _send->begin();
    }
}

void IrTx::sendRaw(const uint16_t *timings, uint16_t count, uint16_t freqHz) {
    ensureInit();
    _send->sendRaw(timings, count, freqHz / 1000);
}

bool IrTx::sendParsed(const char *proto, uint64_t address, uint64_t command, uint16_t bits) {
    ensureInit();
    if (strcasecmp(proto, "NEC") == 0) {
        uint32_t data = static_cast<uint32_t>(_send->encodeNEC(address, command));
        _send->sendNEC(data, bits > 0 ? bits : 32);
    } else if (strcasecmp(proto, "SAMSUNG") == 0 || strcasecmp(proto, "Samsung32") == 0) {
        _send->sendSAMSUNG(command, bits > 0 ? bits : 32);
    } else if (strcasecmp(proto, "SONY") == 0 || strcasecmp(proto, "SIRC") == 0) {
        _send->sendSony(command, bits > 0 ? bits : 12);
    } else if (strcasecmp(proto, "RC5") == 0) {
        _send->sendRC5(command, bits > 0 ? bits : 12);
    } else if (strcasecmp(proto, "RC6") == 0) {
        _send->sendRC6(command, bits > 0 ? bits : 20);
    } else if (strcasecmp(proto, "LG") == 0) {
        _send->sendLG(command, bits > 0 ? bits : 28);
    } else if (strcasecmp(proto, "PANASONIC") == 0) {
        _send->sendPanasonic(static_cast<uint16_t>(address), static_cast<uint32_t>(command));
    } else {
        return false;
    }
    return true;
}

