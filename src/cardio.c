#include "cardio.h"

#include "tusb.h"

void cardio_report(uint8_t type, const uint8_t uid[8])
{
    if (type != 1 && type != 2) return;
    if (tud_hid_n_ready(0)) {
        tud_hid_n_report(0, type, uid, 8);
    }
}
