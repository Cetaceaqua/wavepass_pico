#include "acio.h"

#include <string.h>

#include "hardware/gpio.h"
#include "hardware/uart.h"
#include "pico/stdlib.h"
#include "tusb.h"

#include "board_config.h"
#include "debug.h"

#define ACIO_RX_TIMEOUT_US 1000000u
#define ACIO_SYNC_TIMEOUT_US 5000000u
#define ACIO_MAX_WIRE_BYTES 513u

static uint8_t acio_counter = 1;
static acio_error_t last_error;
static uint32_t sync_attempt_count;
static uint32_t sync_received_bytes;
static uint8_t sync_last_received_byte;

acio_error_t acio_last_error(void) { return last_error; }
uint32_t acio_sync_attempts(void) { return sync_attempt_count; }
uint32_t acio_sync_rx_bytes(void) { return sync_received_bytes; }
uint8_t acio_sync_last_byte(void) { return sync_last_received_byte; }

const char *acio_error_string(acio_error_t error)
{
    switch (error) {
        case ACIO_ERROR_NONE: return "none";
        case ACIO_ERROR_SYNC_TIMEOUT: return "no 0xAA synchronization reply";
        case ACIO_ERROR_RESPONSE_TIMEOUT: return "response byte timeout";
        case ACIO_ERROR_RESPONSE_LENGTH: return "unexpected response length";
        case ACIO_ERROR_RESPONSE_CHECKSUM: return "response checksum mismatch";
        case ACIO_ERROR_RESPONSE_COMMAND: return "response command mismatch";
        case ACIO_ERROR_ENUMERATION: return "node enumeration failed";
        case ACIO_ERROR_VERSION: return "node version request failed";
        case ACIO_ERROR_STARTUP: return "node startup request failed";
        default: return "unknown error";
    }
}

void acio_uart_init(void)
{
    uart_init(ICCX_UART, ICCX_UART_BAUDRATE);
    gpio_set_function(ICCX_UART_TX_PIN, GPIO_FUNC_UART);
    gpio_set_function(ICCX_UART_RX_PIN, GPIO_FUNC_UART);
    uart_set_format(ICCX_UART, 8, 1, UART_PARITY_NONE);
    uart_set_hw_flow(ICCX_UART, false, false);
    uart_set_fifo_enabled(ICCX_UART, true);
}

void acio_uart_drain(void)
{
    while (uart_is_readable(ICCX_UART)) (void)uart_getc(ICCX_UART);
}

void acio_wait_ms(uint32_t milliseconds)
{
    absolute_time_t deadline = make_timeout_time_ms(milliseconds);
    while (absolute_time_diff_us(get_absolute_time(), deadline) > 0) {
        tud_task();
        debug_task();
        tight_loop_contents();
    }
}

static bool read_byte_until(uint8_t *byte, absolute_time_t deadline)
{
    while (!uart_is_readable(ICCX_UART)) {
        tud_task();
        debug_task();
        if (absolute_time_diff_us(get_absolute_time(), deadline) <= 0) {
            return false;
        }
        tight_loop_contents();
    }
    *byte = (uint8_t)uart_getc(ICCX_UART);
    return true;
}

static bool acio_send(const uint8_t *buffer, size_t length)
{
    uint8_t wire[ACIO_MAX_WIRE_BYTES];
    size_t pos = 0;
    uint8_t checksum = 0;
    if (length > 255) {
        return false;
    }

    wire[pos++] = AC_IO_SOF;
    for (size_t i = 0; i < length; i++) {
        uint8_t value = buffer[i];
        checksum += value;
        if (value == AC_IO_SOF || value == AC_IO_ESCAPE) {
            wire[pos++] = AC_IO_ESCAPE;
            wire[pos++] = (uint8_t)~value;
        } else {
            wire[pos++] = value;
        }
    }
    if (checksum == AC_IO_SOF || checksum == AC_IO_ESCAPE) {
        wire[pos++] = AC_IO_ESCAPE;
        wire[pos++] = (uint8_t)~checksum;
    } else {
        wire[pos++] = checksum;
    }
    uart_write_blocking(ICCX_UART, wire, pos);
    uart_tx_wait_blocking(ICCX_UART);
    debug_uart_trace("TX", wire, pos);
    return true;
}

static bool read_decoded_byte(uint8_t *byte, absolute_time_t deadline)
{
    if (!read_byte_until(byte, deadline)) {
        return false;
    }
    if (*byte == AC_IO_ESCAPE) {
        if (!read_byte_until(byte, deadline)) {
            return false;
        }
        *byte = (uint8_t)~*byte;
    }
    return true;
}

static int acio_receive(uint8_t *buffer, size_t expected_payload_size)
{
    uint8_t value;
    absolute_time_t deadline = make_timeout_time_us(ACIO_RX_TIMEOUT_US);
    do {
        if (!read_byte_until(&value, deadline)) {
            last_error = ACIO_ERROR_RESPONSE_TIMEOUT;
            return -1;
        }
    } while (value == AC_IO_SOF);

    size_t length = 0;
    buffer[length++] = value;
    size_t remaining = 4; /* code, sequence and nbytes after address */
    while (remaining > 0) {
        if (!read_decoded_byte(&buffer[length++], deadline)) {
            last_error = ACIO_ERROR_RESPONSE_TIMEOUT;
            return -1;
        }
        remaining--;
    }

    size_t payload_size = buffer[4];
    if (expected_payload_size != 0 && payload_size != expected_payload_size) {
        last_error = ACIO_ERROR_RESPONSE_LENGTH;
        return -1;
    }
    if (payload_size > sizeof(((acio_message_t *)0)->raw)) {
        last_error = ACIO_ERROR_RESPONSE_LENGTH;
        return -1;
    }
    for (size_t i = 0; i < payload_size; i++) {
        if (!read_decoded_byte(&buffer[length++], deadline)) {
            last_error = ACIO_ERROR_RESPONSE_TIMEOUT;
            return -1;
        }
    }
    uint8_t received_checksum;
    if (!read_decoded_byte(&received_checksum, deadline)) {
        last_error = ACIO_ERROR_RESPONSE_TIMEOUT;
        return -1;
    }

    uint8_t checksum = 0;
    for (size_t i = 0; i < length; i++) {
        checksum += buffer[i];
    }
    if (checksum != received_checksum) {
        last_error = ACIO_ERROR_RESPONSE_CHECKSUM;
        return -1;
    }
    debug_uart_trace("RX", buffer, (unsigned)length);
    return (int)length;
}

bool acio_send_and_recv(acio_message_t *msg, size_t expected_payload_size)
{
    msg->seq_no = acio_counter++;
    uint16_t request_code = msg->code;
    size_t request_size = offsetof(acio_message_t, raw) + msg->nbytes;
    if (!acio_send((const uint8_t *)msg, request_size)) {
        return false;
    }
    if (acio_receive((uint8_t *)msg, expected_payload_size) <= 0) {
        return false;
    }
    if (msg->code != request_code) {
        last_error = ACIO_ERROR_RESPONSE_COMMAND;
        return false;
    }
    return true;
}

static bool acio_sync(void)
{
    absolute_time_t deadline = make_timeout_time_us(ACIO_SYNC_TIMEOUT_US);
    uint8_t value;
    sync_attempt_count = 0;
    sync_received_bytes = 0;
    sync_last_received_byte = 0;

    while (absolute_time_diff_us(get_absolute_time(), deadline) > 0) {
        sync_attempt_count++;
        /* Reproduce the PC serial initialization sequence captured through
         * the known-working CDC bridge: 00 x525 followed by AA x40. */
        for (uint i = 0; i < ICCX_SYNC_ZERO_COUNT; i++) {
            uart_putc_raw(ICCX_UART, 0);
            if ((i & 0x0f) == 0) {
                tud_task();
                debug_task();
            }
        }
        for (uint i = 0; i < ICCX_SYNC_AA_COUNT; i++) {
            uart_putc_raw(ICCX_UART, AC_IO_SOF);
        }
        uart_tx_wait_blocking(ICCX_UART);

        /* ICCC answers the preamble with one or more AA synchronization bytes. */
        absolute_time_t response_deadline = make_timeout_time_us(1000000);
        while (absolute_time_diff_us(get_absolute_time(), response_deadline) > 0) {
            tud_task();
            debug_task();
            if (!uart_is_readable(ICCX_UART)) {
                tight_loop_contents();
                continue;
            }
            value = (uint8_t)uart_getc(ICCX_UART);
            sync_received_bytes++;
            sync_last_received_byte = value;
            if (value == AC_IO_SOF) {
                while (uart_is_readable(ICCX_UART)) (void)uart_getc(ICCX_UART);
                return true;
            }
        }
        acio_wait_ms(10);
    }
    last_error = ACIO_ERROR_SYNC_TIMEOUT;
    return false;
}

bool acio_open(void)
{
    last_error = ACIO_ERROR_NONE;
    bool synchronized = acio_sync();
    if (!synchronized) return false;

    acio_message_t msg = {0};
    msg.code = acio_u16(AC_IO_CMD_ASSIGN_ADDRS);
    msg.nbytes = 1;
    msg.raw[0] = 0;
    if (!acio_send_and_recv(&msg, 1) || msg.raw[0] == 0 || msg.raw[0] > 16) {
        if (last_error == ACIO_ERROR_NONE) last_error = ACIO_ERROR_ENUMERATION;
        return false;
    }
    uint8_t node_count = msg.raw[0];

    for (uint8_t node = 1; node <= node_count; node++) {
        acio_wait_ms(500);
        memset(&msg, 0, sizeof(msg));
        msg.addr = node;
        msg.code = acio_u16(AC_IO_CMD_GET_VERSION);
        if (!acio_send_and_recv(&msg, 44)) {
            if (last_error == ACIO_ERROR_NONE) last_error = ACIO_ERROR_VERSION;
            return false;
        }
    }
    for (uint8_t node = 1; node <= node_count; node++) {
        acio_wait_ms(500);
        memset(&msg, 0, sizeof(msg));
        msg.addr = node;
        msg.code = acio_u16(AC_IO_CMD_START_UP);
        if (!acio_send_and_recv(&msg, 1)) {
            if (last_error == ACIO_ERROR_NONE) last_error = ACIO_ERROR_STARTUP;
            return false;
        }
    }
    return true;
}
