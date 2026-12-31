#include "frame_codec.h"

namespace RwFrame {

namespace {

enum class RxState : uint8_t {
    WAIT_MAGIC_0,
    WAIT_MAGIC_1,
    WAIT_HEADER,
    WAIT_PAYLOAD,
};

RxState s_state = RxState::WAIT_MAGIC_0;
uint8_t s_header[HEADER_SIZE];
size_t s_hdrPos = 0;
uint8_t s_payload[MAX_PAYLOAD_SIZE];
uint32_t s_expectedLen = 0;
size_t s_payPos = 0;
uint8_t s_type = 0;
uint8_t s_id = 0;

} // namespace

void begin(uint32_t baud) {
    Serial.setRxBufferSize(1024);
    Serial.begin(baud);
}

void poll(FrameHandler handler) {
    while (Serial.available() > 0) {
        const uint8_t b = static_cast<uint8_t>(Serial.read());

        switch (s_state) {
            case RxState::WAIT_MAGIC_0:
                if (b == MAGIC_0) {
                    s_header[0] = b;
                    s_state = RxState::WAIT_MAGIC_1;
                }
                break;

            case RxState::WAIT_MAGIC_1:
                if (b == MAGIC_1) {
                    s_header[1] = b;
                    s_hdrPos = 2;
                    s_state = RxState::WAIT_HEADER;
                } else if (b != MAGIC_0) {
                    s_state = RxState::WAIT_MAGIC_0;
                }
                break;

            case RxState::WAIT_HEADER:
                s_header[s_hdrPos++] = b;
                if (s_hdrPos >= HEADER_SIZE) {
                    s_type = s_header[2];
                    s_id = s_header[3];
                    s_expectedLen =
                        static_cast<uint32_t>(s_header[4]) |
                        (static_cast<uint32_t>(s_header[5]) << 8) |
                        (static_cast<uint32_t>(s_header[6]) << 16) |
                        (static_cast<uint32_t>(s_header[7]) << 24);

                    if (s_expectedLen > MAX_PAYLOAD_SIZE) {
                        s_state = RxState::WAIT_MAGIC_0;
                    } else if (s_expectedLen == 0) {
                        if (handler) handler(static_cast<Type>(s_type), s_id, nullptr, 0);
                        s_state = RxState::WAIT_MAGIC_0;
                    } else {
                        s_payPos = 0;
                        s_state = RxState::WAIT_PAYLOAD;
                    }
                }
                break;

            case RxState::WAIT_PAYLOAD:
                s_payload[s_payPos++] = b;
                if (s_payPos >= s_expectedLen) {
                    if (handler) handler(static_cast<Type>(s_type), s_id, s_payload, s_expectedLen);
                    s_state = RxState::WAIT_MAGIC_0;
                }
                break;
        }
    }
}

bool send(Type type, uint8_t id, const uint8_t *payload, size_t len) {
    if (len > MAX_PAYLOAD_SIZE) return false;

    uint8_t header[HEADER_SIZE];
    header[0] = MAGIC_0;
    header[1] = MAGIC_1;
    header[2] = static_cast<uint8_t>(type);
    header[3] = id;
    header[4] = static_cast<uint8_t>(len & 0xFF);
    header[5] = static_cast<uint8_t>((len >> 8) & 0xFF);
    header[6] = static_cast<uint8_t>((len >> 16) & 0xFF);
    header[7] = static_cast<uint8_t>((len >> 24) & 0xFF);

    Serial.write(header, HEADER_SIZE);
    if (len > 0 && payload != nullptr) {
        Serial.write(payload, len);
    }
    return true;
}

bool sendJson(Type type, uint8_t id, const char *jsonStr, size_t len) {
    return send(type, id, reinterpret_cast<const uint8_t *>(jsonStr), len);
}

} // namespace RwFrame

