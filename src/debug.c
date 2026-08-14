#include "debug.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "tusb.h"

#define DEBUG_BUFFER_SIZE 1024u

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
