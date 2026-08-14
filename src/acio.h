#ifndef ACIO_H
#define ACIO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define AC_IO_SOF 0xaa
#define AC_IO_ESCAPE 0xff

enum ac_io_cmd {
    AC_IO_CMD_ASSIGN_ADDRS = 0x0001,
    AC_IO_CMD_GET_VERSION = 0x0002,
    AC_IO_CMD_START_UP = 0x0003,
};

typedef struct __attribute__((packed)) {
    uint8_t addr;
    uint16_t code;
    uint8_t seq_no;
    uint8_t nbytes;
    uint8_t raw[255];
} acio_message_t;

typedef enum {
    ACIO_ERROR_NONE,
    ACIO_ERROR_SYNC_TIMEOUT,
    ACIO_ERROR_RESPONSE_TIMEOUT,
    ACIO_ERROR_RESPONSE_LENGTH,
    ACIO_ERROR_RESPONSE_CHECKSUM,
    ACIO_ERROR_RESPONSE_COMMAND,
    ACIO_ERROR_ENUMERATION,
    ACIO_ERROR_VERSION,
    ACIO_ERROR_STARTUP,
} acio_error_t;

void acio_uart_init(void);
void acio_uart_drain(void);
void acio_wait_ms(uint32_t milliseconds);
bool acio_open(void);
bool acio_send_and_recv(acio_message_t *msg, size_t expected_payload_size);
acio_error_t acio_last_error(void);
const char *acio_error_string(acio_error_t error);
uint32_t acio_sync_attempts(void);
uint32_t acio_sync_rx_bytes(void);
uint8_t acio_sync_last_byte(void);

static inline uint16_t acio_u16(uint16_t value) {
    return __builtin_bswap16(value);
}

#endif
