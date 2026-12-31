#pragma once

#include <Arduino.h>

// Wire format compatible with NRSuite-Android FrameCodec:
//   [0xAD 0xDE][type:1B][id:1B][payload_len:4B LE][payload:NB]
namespace RwFrame {

static constexpr uint8_t MAGIC_0 = 0xAD;
static constexpr uint8_t MAGIC_1 = 0xDE;
static constexpr size_t HEADER_SIZE = 8;
static constexpr size_t MAX_PAYLOAD_SIZE = 4096;

enum class Type : uint8_t {
    COMMAND    = 0x01,
    RESPONSE   = 0x02,
    EVENT      = 0x03,
    BIN_STREAM = 0x04,
    ACK        = 0x05,
};

// Subtypes carried in byte 0 of BIN_STREAM frames
enum class StreamSubType : uint8_t {
    CC1101_SPECTRUM = 0x10,
    NRF24_SPECTRUM  = 0x20,
    WIFI_PCAP       = 0x30,
};

using FrameHandler = void (*)(Type type, uint8_t id, const uint8_t *payload, size_t len);

void begin(uint32_t baud = 115200);
void poll(FrameHandler handler);
bool send(Type type, uint8_t id, const uint8_t *payload, size_t len);
bool sendJson(Type type, uint8_t id, const char *jsonStr, size_t len);

} // namespace RwFrame

