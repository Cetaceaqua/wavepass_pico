#include "cardio.h"

#include <stdbool.h>
#include <string.h>

#include "tusb.h"

static uint8_t pending_type;
static uint8_t pending_uid[8];

void cardio_report(uint8_t type, const uint8_t uid[8])
{
    if (type != 1 && type != 2) return;
    if (tud_hid_n_ready(0)) {
        tud_hid_n_report(0, type, uid, 8);
    }
}

void cardio_cache(uint8_t type, const uint8_t uid[8])
{
    if (type != 1 && type != 2) return;
    pending_type = type;
    memcpy(pending_uid, uid, sizeof(pending_uid));
}

bool cardio_report_pending(void)
{
    if (pending_type == 0 || !tud_hid_n_ready(0)) return false;
    cardio_report(pending_type, pending_uid);
    pending_type = 0;
    return true;
}
