#include <stdbool.h>
#include <stdint.h>

#include "pico/stdlib.h"
#include "hardware/flash.h"
#include "hardware/sync.h"
#include "pico/flash.h"
#include "pico/multicore.h"
#include "tusb.h"

#include "board_config.h"
#include "acio.h"
#include "bridge.h"
#include "cardio.h"
#include "cli.h"
#include "commands.h"
#include "debug.h"
#include "iccx.h"
#include "light.h"
#include "save.h"
#include "settings.h"
#include "usb_descriptors.h"

#define ICCX_RETRY_DELAY_MS 250u

static absolute_time_t next_card_report;

static bool reader_start(void)
{
    debug_event_printf("[ICCC] ACIO synchronization and enumeration...\r\n");
    if (!acio_open()) {
        debug_event_printf("[ICCC] ACIO open failed: %s.\r\n", acio_error_string(acio_last_error()));
        if (acio_last_error() == ACIO_ERROR_SYNC_TIMEOUT) {
            debug_event_printf("[ICCC] Sync diagnostic: TX attempts=%lu, RX bytes=%lu, last RX=0x%02X.\r\n",
                         (unsigned long)acio_sync_attempts(),
                         (unsigned long)acio_sync_rx_bytes(), acio_sync_last_byte());
        }
        debug_event_printf("[ICCC] Check ICCC 5 V/GND, common ground, MAX3232 3.3 V logic supply, and RX/TX wiring.\r\n");
        return false;
    }
    debug_event_printf("[ICCC] ACIO node detected; starting %s ICCC protocol...\r\n",
                 settings_encrypted() ? "encrypted" : "plaintext");
    if (!iccx_init(0, settings_encrypted())) {
        debug_event_printf("[ICCC] Queue loop or key exchange failed.\r\n");
        return false;
    }
    debug_event_printf("[ICCC] Connected and ready.\r\n");
    return true;
}

int main(void)
{
    stdio_init_all();
    flash_safe_execute_core_init();
    acio_uart_init();
    tusb_init();
    settings_init();
    light_init();
    cli_init("wavepass>", "\r\n     << Wavepass Pico >>\r\n"
                           " https://github.com/Cetaceaqua/wavepass_pico\r\n");
    commands_init();
    debug_event_printf("\r\nWavepass Pico CLI starting\r\n");
    debug_event_printf("UART0: %u 8N1\r\n", ICCX_UART_BAUDRATE);

    bool reader_ready = false;
    absolute_time_t retry_at = get_absolute_time();
    next_card_report = get_absolute_time();

    while (true) {
        tud_task();
        cli_task();
        debug_task();
        save_loop();
        light_update();

        if (settings_take_reader_restart()) {
            reader_ready = false;
            settings_set_reader_connected(false);
            bridge_reset();
            acio_uart_drain();
            retry_at = get_absolute_time();
        }

        if (settings_mode() == APP_MODE_NATIVE) {
            bridge_task();
            continue;
        }

        if (!reader_ready) {
            if (absolute_time_diff_us(get_absolute_time(), retry_at) <= 0) {
                reader_ready = reader_start();
                settings_set_reader_connected(reader_ready);
                retry_at = make_timeout_time_ms(ICCX_RETRY_DELAY_MS);
            }
            continue;
        }

        uint8_t uid[8];
        uint8_t type;
        uint16_t key_state;
        if (!iccx_scan_card(&type, uid, &key_state, settings_encrypted())) {
            debug_event_printf("[ICCC] Poll failed; reconnecting.\r\n");
            reader_ready = false;
            settings_set_reader_connected(false);
            retry_at = make_timeout_time_ms(ICCX_RETRY_DELAY_MS);
            continue;
        }

        (void)key_state; /* Keypad HID is intentionally outside this ICCC-only target. */
        if (type != 0) {
            cardio_cache(type, uid);
            settings_set_last_card(type, uid);
        } else {
            settings_note_no_card();
        }
        if (absolute_time_diff_us(get_absolute_time(), next_card_report) <= 0 && cardio_report_pending()) {
            next_card_report = make_timeout_time_ms(settings_card_interval_ms());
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
        debug_event_printf("[LED] RGB: #%02X%02X%02X\r\n", buffer[0], buffer[1], buffer[2]);
    }
}

void tud_cdc_line_state_cb(uint8_t interface, bool dtr, bool rts)
{
    (void)rts;
    if (interface == 0 && dtr) {
        debug_event_printf("[USB] CLI port connected.\r\n");
    }
}
