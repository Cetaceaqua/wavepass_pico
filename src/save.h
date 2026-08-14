/* Adapted from aic_pico/src/save.h. */
#ifndef SAVE_H
#define SAVE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

void save_init(uint32_t magic);
void save_loop(void);
void *save_alloc(size_t size, const void *defaults, void (*after_load)(void));
void save_request(bool immediately);
bool save_pending(void);
bool save_last_success(void);

#endif
