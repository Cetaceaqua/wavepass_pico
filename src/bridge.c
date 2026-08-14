#include "bridge.h"

#include <stdbool.h>
#include <stdint.h>

#include "hardware/uart.h"
#include "tusb.h"

#include "board_config.h"
#include "debug.h"

#define BRIDGE_CDC_INTERFACE 1u
#define BRIDGE_RX_BUFFER_SIZE 512u
#define BRIDGE_TRACE_LIMIT 128u

static uint8_t uart_to_usb[BRIDGE_RX_BUFFER_SIZE];
static unsigned uart_to_usb_write;
static unsigned uart_to_usb_read;
static uint32_t usb_to_iccc_trace_count;
static uint32_t iccc_to_usb_trace_count;
#if ICCX_BRIDGE_TRACE
static uint32_t usb_to_iccc_leading_zeros;
static bool usb_to_iccc_trace_started;
#endif

static void trace_bytes(const char *direction, const uint8_t *data, uint32_t count,
                        uint32_t *trace_count, bool skip_leading_zeros)
{
#if ICCX_BRIDGE_TRACE
    uint32_t start = 0;
    if (skip_leading_zeros && !usb_to_iccc_trace_started) {
        while (start < count && data[start] == 0) {
            usb_to_iccc_leading_zeros++;
            start++;
        }
        if (start == count) return;
        usb_to_iccc_trace_started = true;
        debug_printf("[Bridge USB->ICCC] skipped %lu leading 00 bytes\r\n",
                     (unsigned long)usb_to_iccc_leading_zeros);
    }
    if (*trace_count >= BRIDGE_TRACE_LIMIT) return;
    count -= start;
    if (count > BRIDGE_TRACE_LIMIT - *trace_count) count = BRIDGE_TRACE_LIMIT - *trace_count;
    debug_printf("[Bridge %s]", direction);
    for (uint32_t i = 0; i < count; i++) debug_printf(" %02X", data[start + i]);
    debug_printf("\r\n");
    *trace_count += count;
#else
    (void)direction;
    (void)data;
    (void)count;
    (void)trace_count;
    (void)skip_leading_zeros;
#endif
}

static bool uart_to_usb_full(void)
{
    return (uart_to_usb_write + 1u) % BRIDGE_RX_BUFFER_SIZE == uart_to_usb_read;
}

static void queue_uart_rx(void)
{
    while (uart_is_readable(ICCX_UART) && !uart_to_usb_full()) {
        uart_to_usb[uart_to_usb_write] = (uint8_t)uart_getc(ICCX_UART);
        uart_to_usb_write = (uart_to_usb_write + 1u) % BRIDGE_RX_BUFFER_SIZE;
    }
}

static void send_usb_rx(void)
{
    if (uart_to_usb_read == uart_to_usb_write) return;
    uint32_t available = tud_cdc_n_write_available(BRIDGE_CDC_INTERFACE);
    uint8_t chunk[64];
    unsigned length = 0;
    while (((uart_to_usb_read + length) % BRIDGE_RX_BUFFER_SIZE) != uart_to_usb_write &&
           length < sizeof(chunk) && length < available) {
        chunk[length] = uart_to_usb[(uart_to_usb_read + length) % BRIDGE_RX_BUFFER_SIZE];
        length++;
    }
    if (length > 0) {
        uint32_t written = tud_cdc_n_write(BRIDGE_CDC_INTERFACE, chunk, length);
        uart_to_usb_read = (uart_to_usb_read + written) % BRIDGE_RX_BUFFER_SIZE;
        trace_bytes("ICCC->USB", chunk, written, &iccc_to_usb_trace_count, false);
        tud_cdc_n_write_flush(BRIDGE_CDC_INTERFACE);
    }
}

static void send_uart_tx(void)
{
    uint8_t chunk[64];
    uint32_t available = tud_cdc_n_available(BRIDGE_CDC_INTERFACE);
    if (available == 0) return;
    if (available > sizeof(chunk)) available = sizeof(chunk);
    uint32_t count = tud_cdc_n_read(BRIDGE_CDC_INTERFACE, chunk, available);
    if (count > 0) {
        trace_bytes("USB->ICCC", chunk, count, &usb_to_iccc_trace_count, true);
        uart_write_blocking(ICCX_UART, chunk, count);
    }
}

void bridge_task(void)
{
    /* No protocol parsing, escaping, line-ending conversion, or debug writes. */
    queue_uart_rx();
    send_usb_rx();
    send_uart_tx();
}
