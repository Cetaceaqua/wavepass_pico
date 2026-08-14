#include <stdbool.h>
#include <stdint.h>

#include "pico/stdlib.h"
#include "tusb.h"

#include "board_config.h"
#include "acio.h"
#include "bridge.h"
#include "cardio.h"
#include "debug.h"
#include "iccx.h"
#include "light.h"
#include "usb_descriptors.h"

#define CARDIO_COOLDOWN_US 3000000u
#define ICCX_RETRY_DELAY_MS 250u

static absolute_time_t next_card_report;

static bool reader_start(void)
{
    debug_printf("[ICCC] ACIO synchronization and enumeration...\r\n");
    if (!acio_open()) {
        debug_printf("[ICCC] ACIO open failed: %s.\r\n", acio_error_string(acio_last_error()));
        if (acio_last_error() == ACIO_ERROR_SYNC_TIMEOUT) {
            debug_printf("[ICCC] Sync diagnostic: TX attempts=%lu, RX bytes=%lu, last RX=0x%02X.\r\n",
                         (unsigned long)acio_sync_attempts(),
                         (unsigned long)acio_sync_rx_bytes(), acio_sync_last_byte());
        }
        debug_printf("[ICCC] Check ICCC 5 V/GND, common ground, MAX3232 3.3 V logic supply, and RX/TX wiring.\r\n");
        return false;
    }
    if (acio_last_error() == ACIO_ERROR_SYNC_TIMEOUT) {
        debug_printf("[ICCC] No AA echo; ACIO enumeration fallback succeeded.\r\n");
    }
    debug_printf("[ICCC] ACIO node detected; starting encrypted ICCC protocol...\r\n");
    if (!iccx_init(0, ICCX_ENCRYPTED_DEFAULT)) {
        debug_printf("[ICCC] Queue loop or key exchange failed.\r\n");
        return false;
    }
    debug_printf("[ICCC] Connected and ready.\r\n");
    return true;
}

int main(void)
{
    stdio_init_all();
    acio_uart_init();
    light_init();
    tusb_init();
    debug_printf("\r\nWavepass Pico debug console\r\n");
    debug_printf("UART0: %u 8N1, ICCC encrypted mode enabled\r\n", ICCX_UART_BAUDRATE);
    if (ICCX_USB_BRIDGE_MODE) {
        debug_printf("[Bridge] Raw UART0 <-> CDC bridge mode enabled.\r\n");
    }

    bool reader_ready = false;
    absolute_time_t retry_at = get_absolute_time();
    next_card_report = get_absolute_time();

    while (true) {
        tud_task();
        debug_task();

        if (ICCX_USB_BRIDGE_MODE) {
            bridge_task();
            continue;
        }

        if (!reader_ready) {
            if (absolute_time_diff_us(get_absolute_time(), retry_at) <= 0) {
                reader_ready = reader_start();
                retry_at = make_timeout_time_ms(ICCX_RETRY_DELAY_MS);
            }
            continue;
        }

        uint8_t uid[8];
        uint8_t type;
        uint16_t key_state;
        if (!iccx_scan_card(&type, uid, &key_state, ICCX_ENCRYPTED_DEFAULT)) {
            debug_printf("[ICCC] Poll failed; reconnecting.\r\n");
            reader_ready = false;
            retry_at = make_timeout_time_ms(ICCX_RETRY_DELAY_MS);
            continue;
        }

        (void)key_state; /* Keypad HID is intentionally outside this ICCC-only target. */
        if (type != 0 && absolute_time_diff_us(get_absolute_time(), next_card_report) <= 0) {
            cardio_report(type, uid);
            debug_printf("[CardIO] %s UID: %02X%02X%02X%02X%02X%02X%02X%02X (HID sent)\r\n",
                         type == 1 ? "ISO15693" : "FeliCa",
                         uid[0], uid[1], uid[2], uid[3], uid[4], uid[5], uid[6], uid[7]);
            next_card_report = make_timeout_time_us(CARDIO_COOLDOWN_US);
        }
    }
}

uint16_t tud_hid_get_report_cb(uint8_t interface, uint8_t report_id,
                               hid_report_type_t report_type, uint8_t *buffer,
                               uint16_t requested_length)
{
    (void)interface;
    (void)report_id;
    (void)report_type;
    (void)buffer;
    (void)requested_length;
    return 0;
}

void tud_hid_set_report_cb(uint8_t interface, uint8_t report_id,
                           hid_report_type_t report_type, uint8_t const *buffer,
                           uint16_t buffer_size)
{
    /* Matches aic_pico: report 3 carries RGB in its first three output bytes. */
    if (interface == 1 && report_id == REPORT_ID_LIGHTS &&
        report_type == HID_REPORT_TYPE_OUTPUT && buffer_size >= 3) {
        light_set_rgb(buffer[0], buffer[1], buffer[2]);
        debug_printf("[LED] RGB: #%02X%02X%02X\r\n", buffer[0], buffer[1], buffer[2]);
    }
}

void tud_cdc_line_state_cb(uint8_t interface, bool dtr, bool rts)
{
    (void)rts;
    if (interface == 0 && dtr) {
        debug_printf("[USB] Debug console connected.\r\n");
    }
}
