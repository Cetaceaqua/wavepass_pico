#ifndef LIGHT_H
#define LIGHT_H

#include <stdint.h>

void light_init(void);
void light_set_rgb(uint8_t red, uint8_t green, uint8_t blue);
void light_update(void);

#endif
