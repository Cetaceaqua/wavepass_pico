#include "bridge.h"

#include <stdbool.h>
#include <stdint.h>

#include "hardware/uart.h"
#include "tusb.h"

#include "board_config.h"
#include "debug.h"

#define BRIDGE_CDC_INTERFACE 1u
#define BRIDGE_RX_BUFFER_SIZE 512u

static uint8_t uart_to_usb[BRIDGE_RX_BUFFER_SIZE];
static unsigned uart_to_usb_write;
static unsigned uart_to_usb_read;

void bridge_reset(void)
{
    uart_to_usb_write = 0;
    uart_to_usb_read = 0;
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
        debug_uart_trace("ICCC->USB", chunk, written);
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
        debug_uart_trace("USB->ICCC", chunk, count);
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
