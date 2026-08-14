#ifndef DEBUG_H
#define DEBUG_H

#include <stdint.h>

void debug_printf(const char *format, ...);
void debug_event_printf(const char *format, ...);
void debug_task(void);
void debug_uart_trace(const char *direction, const uint8_t *data, unsigned length);

#endif
