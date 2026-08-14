#include "iccx.h"

#include <string.h>

#include "pico/stdlib.h"

#include "acio.h"
#include "cipher.h"

enum {
    ICCX_QUEUE_LOOP_START = 0x0130,
    ICCX_ENGAGE = 0x0131,
    ICCX_POLL = 0x0134,
    ICCX_KEY_EXCHANGE = 0x0160,
    ICCX_FEL_ENGAGE = 0x0161,
    ICCX_FEL_POLL = 0x0164,
};

typedef struct __attribute__((packed)) {
    uint8_t sensor_state;
    uint8_t card_type;
    uint8_t uid[8];
    uint8_t unknown;
    uint8_t keypad_started;
    uint8_t key_events[2];
    uint16_t key_state;
} iccx_state_t;

static cipher_t crypto;

static bool transact(uint8_t address, uint16_t command, const uint8_t *request,
                     uint8_t request_length, acio_message_t *response)
{
    acio_message_t msg = {0};
    msg.addr = address;
    msg.code = acio_u16(command);
    msg.nbytes = request_length;
    if (request_length > 0) {
        memcpy(msg.raw, request, request_length);
    }
    if (!acio_send_and_recv(&msg, 0)) {
        return false;
    }
    *response = msg;
    return true;
}

static bool key_exchange(uint8_t address)
{
    static const uint8_t client_key_bytes[4] = {0x29, 0x23, 0xbe, 0x84};
    acio_message_t response;
    if (!transact(address, ICCX_KEY_EXCHANGE, client_key_bytes, sizeof(client_key_bytes), &response) ||
        response.nbytes != 4) {
        return false;
    }
    uint32_t client_key = 0x2923be84u;
    uint32_t reader_key = ((uint32_t)response.raw[0] << 24) | ((uint32_t)response.raw[1] << 16) |
                          ((uint32_t)response.raw[2] << 8) | response.raw[3];
    cipher_set_keys(&crypto, client_key, reader_key);
    acio_wait_ms(200);
    return true;
}

bool iccx_init(uint8_t node_id, bool encrypted)
{
    uint8_t request = 0;
    acio_message_t response;
    uint8_t address = node_id + 1;
    if (!transact(address, ICCX_QUEUE_LOOP_START, &request, 1, &response)) {
        return false;
    }
    acio_wait_ms(200);
    return !encrypted || key_exchange(address);
}

static bool read_card(uint8_t address, bool encrypted)
{
    acio_message_t response;
    if (encrypted) {
        static const uint8_t request[] = {0x00, 0x03, 0xff, 0xff};
        return transact(address, ICCX_FEL_ENGAGE, request, sizeof(request), &response);
    }
    uint8_t request = sizeof(iccx_state_t);
    return transact(address, ICCX_ENGAGE, &request, 1, &response);
}

static bool get_state(uint8_t address, iccx_state_t *state, bool encrypted)
{
    acio_message_t response;
    if (encrypted) {
        acio_wait_ms(60); /* Required by ICCB/ICCC before encrypted poll. */
    }
    /* FEL_POLL requests the plaintext state size (16). The encrypted reply
     * carries those 16 bytes plus its two-byte CRC (18). */
    uint8_t request = sizeof(iccx_state_t);
    if (!transact(address, encrypted ? ICCX_FEL_POLL : ICCX_POLL, &request, 1, &response)) {
        return false;
    }
    if (encrypted) {
        if (response.nbytes != sizeof(iccx_state_t) + 2) {
            return false;
        }
        cipher_crypt(&crypto, response.raw, response.nbytes);
        uint16_t received_crc = ((uint16_t)response.raw[16] << 8) | response.raw[17];
        if (received_crc != cipher_crc_ccitt(response.raw, sizeof(iccx_state_t))) {
            return false;
        }
    } else if (response.nbytes != sizeof(iccx_state_t)) {
        return false;
    }
    memcpy(state, response.raw, sizeof(*state));
    return true;
}

bool iccx_scan_card(uint8_t *type, uint8_t uid[8], uint16_t *key_state, bool encrypted)
{
    iccx_state_t state;
    *type = 0;
    if (!read_card(1, encrypted) || !get_state(1, &state, encrypted)) {
        return false;
    }
    *key_state = state.key_state;
    if (state.sensor_state == 0x02) {
        memcpy(uid, state.uid, 8);
        *type = (state.card_type & 0x0f) + 1;
    }
    return true;
}
