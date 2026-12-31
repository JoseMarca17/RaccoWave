#pragma once

#include <Arduino.h>
#include <IRsend.h>

class IrTx {
public:
    void setup();
    void off();
    bool sendParsed(const char *proto, uint64_t address, uint64_t command, uint16_t bits);
    void sendRaw(const uint16_t *timings, uint16_t count, uint16_t freqHz);

private:
    void ensureInit();
    IRsend *_send = nullptr;
};

