#ifndef ICCX_H
#define ICCX_H

#include <stdbool.h>
#include <stdint.h>

bool iccx_init(uint8_t node_id, bool encrypted);
bool iccx_scan_card(uint8_t *type, uint8_t uid[8], uint16_t *key_state, bool encrypted);

#endif
