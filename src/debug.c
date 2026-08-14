#include "debug.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "tusb.h"

#include "settings.h"

#define DEBUG_BUFFER_SIZE 4096u

static char buffer[DEBUG_BUFFER_SIZE];
static unsigned write_pos;
static unsigned read_pos;

static void queue_byte(char value)
{
    unsigned next = (write_pos + 1u) % DEBUG_BUFFER_SIZE;
    if (next == read_pos) {
        read_pos = (read_pos + 1u) % DEBUG_BUFFER_SIZE;
    }
    buffer[write_pos] = value;
    write_pos = next;
}

void debug_printf(const char *format, ...)
{
    char message[192];
    va_list args;
    va_start(args, format);
    int length = vsnprintf(message, sizeof(message), format, args);
    va_end(args);
    if (length <= 0) return;
    unsigned count = (unsigned)length;
    if (count >= sizeof(message)) count = sizeof(message) - 1u;
    for (unsigned i = 0; i < count; i++) queue_byte(message[i]);
}

void debug_event_printf(const char *format, ...)
{
    if (!settings_uart_monitor()) return;
    char message[192];
    va_list args;
    va_start(args, format);
    int length = vsnprintf(message, sizeof(message), format, args);
    va_end(args);
    if (length <= 0) return;
    unsigned count = (unsigned)length;
    if (count >= sizeof(message)) count = sizeof(message) - 1u;
    for (unsigned i = 0; i < count; i++) queue_byte(message[i]);
}

void debug_task(void)
{
    if (!tud_cdc_n_connected(0) || read_pos == write_pos) return;
    char chunk[64];
    unsigned length = 0;
    unsigned available = tud_cdc_n_write_available(0);
    while (((read_pos + length) % DEBUG_BUFFER_SIZE) != write_pos &&
           length < sizeof(chunk) && length < available) {
        chunk[length] = buffer[(read_pos + length) % DEBUG_BUFFER_SIZE];
        length++;
    }
    if (length > 0) {
        uint32_t written = tud_cdc_n_write(0, chunk, length);
        read_pos = (read_pos + written) % DEBUG_BUFFER_SIZE;
        tud_cdc_n_write_flush(0);
    }
}

void debug_uart_trace(const char *direction, const uint8_t *data, unsigned length)
{
    if (!settings_uart_monitor()) return;
    char message[192];
    int written = snprintf(message, sizeof(message), "[UART %s]", direction);
    if (written < 0) return;
    size_t position = (size_t)written;
    for (unsigned i = 0; i < length && position + 4 < sizeof(message); i++) {
        written = snprintf(message + position, sizeof(message) - position, " %02X", data[i]);
        if (written < 0) return;
        position += (size_t)written;
    }
    if (position + 3 < sizeof(message)) {
        message[position++] = '\r';
        message[position++] = '\n';
        message[position] = '\0';
    }
    debug_printf("%s", message);
}
