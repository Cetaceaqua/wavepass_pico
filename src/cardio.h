#ifndef CARDIO_H
#define CARDIO_H

#include <stdbool.h>
#include <stdint.h>

void cardio_report(uint8_t type, const uint8_t uid[8]);
void cardio_cache(uint8_t type, const uint8_t uid[8]);
bool cardio_report_pending(void);

#endif
