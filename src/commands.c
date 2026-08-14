/* Command set built on the aic_pico CLI registration API. */
#include "commands.h"

#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "hardware/clocks.h"

#include "cli.h"
#include "debug.h"
#include "light.h"
#include "settings.h"

static void display_settings(void)
{
    uint8_t card_type;
    uint8_t card_uid[8];
    const char *light_mode[] = { "HID", "Reactive", "White", "Breathe", "Rainbow", "Off" };

    debug_printf("[System]\r\n");
    debug_printf("    Processor: RP2040\r\n");
    debug_printf("    Clock: %lu MHz\r\n", (unsigned long)(clock_get_hz(clk_sys) / 1000000u));
    debug_printf("[Light]\r\n");
    debug_printf("    RGB-%s (GRB)\r\n", settings_light_mode() == LIGHT_MODE_HID ? "ON" : "OFF");
    debug_printf("    Level: Idle-%u, Active-%u\r\n",
                 settings_light_idle_level(), settings_light_active_level());
    debug_printf("    Pattern: %s\r\n", light_mode[settings_light_mode()]);
    debug_printf("[Reader]\r\n");
    debug_printf("    Mode: %s\r\n", settings_mode() == APP_MODE_CARDIO ? "CardIO" : "Native");
    if (settings_mode() == APP_MODE_NATIVE) {
        debug_printf("    ICCx: Bridged\r\n");
    } else {
        debug_printf("    ICCC: %s\r\n", settings_reader_connected() ? "Connected" : "Offline");
    }
    if (settings_get_last_card(&card_type, card_uid)) {
        debug_printf("    Detected: %s %02X%02X%02X%02X%02X%02X%02X%02X\r\n",
                     card_type == 1 ? "ISO15693" : "FeliCa",
                     card_uid[0], card_uid[1], card_uid[2], card_uid[3],
                     card_uid[4], card_uid[5], card_uid[6], card_uid[7]);
    } else {
        debug_printf("    Detected: None\r\n");
    }
    debug_printf("    Encrypted: %s\r\n", settings_encrypted() ? "ON" : "OFF");
    debug_printf("[Runtime]\r\n");
    debug_printf("    Interval: %lu ms\r\n", (unsigned long)settings_card_interval_ms());
    debug_printf("    Monitor: %s\r\n", settings_uart_monitor() ? "ON" : "OFF");
    debug_printf("    Flash: %s\r\n", settings_is_dirty() ? "Save pending" : "Saved");
}

static void handle_display(int argc, char *argv[])
{
    (void)argv;
    if (argc == 0) display_settings();
    else debug_printf("Usage: display\r\n");
}

static void handle_save(int argc, char *argv[])
{
    (void)argv;
    if (argc != 0) { debug_printf("Usage: save\r\n"); return; }
    debug_printf(settings_save() ? "Settings saved.\r\n" : "Flash save failed.\r\n");
}

static void handle_factory(int argc, char *argv[])
{
    (void)argv;
    if (argc != 0) { debug_printf("Usage: factory\r\n"); return; }
    settings_factory_reset();
    debug_printf("Factory reset done.\r\n");
}

static void handle_mode(int argc, char *argv[])
{
    const char *options[] = { "cardio", "native" };
    if (argc != 1) { debug_printf("Usage: mode <cardio|native>\r\n"); return; }
    int mode = cli_match_prefix(options, 2, argv[0]);
    if (mode < 0) { debug_printf("Usage: mode <cardio|native>\r\n"); return; }
    settings_set_mode((app_mode_t)mode);
    debug_printf("Mode changed.\r\n");
}

static void handle_encrypted(int argc, char *argv[])
{
    const char *options[] = { "on", "off" };
    if (argc != 1) { debug_printf("Usage: encrypted <on|off>\r\n"); return; }
    int value = cli_match_prefix(options, 2, argv[0]);
    if (value < 0) { debug_printf("Usage: encrypted <on|off>\r\n"); return; }
    settings_set_encrypted(value == 0);
    debug_printf("Encrypted protocol: %s\r\n", value == 0 ? "ON" : "OFF");
}

static void handle_interval(int argc, char *argv[])
{
    if (argc != 1 || !settings_set_card_interval_ms((uint32_t)cli_extract_non_neg_int(argv[0], 0))) {
        debug_printf("Usage: interval <250..60000>\r\n"); return;
    }
    debug_printf("Interval: %lu ms\r\n", (unsigned long)settings_card_interval_ms());
}

static void handle_level(int argc, char *argv[])
{
    int idle;
    int active;
    if (argc != 2 || (idle = cli_extract_non_neg_int(argv[0], 0)) < 0 ||
        (active = cli_extract_non_neg_int(argv[1], 0)) < 0 || idle > 255 || active > 255) {
        debug_printf("Usage: level <idle> <active>\r\n");
        return;
    }
    settings_set_light_levels((uint8_t)idle, (uint8_t)active);
    debug_printf("Level: Idle-%d, Active-%d\r\n", idle, active);
}

static void handle_monitor(int argc, char *argv[])
{
    const char *options[] = { "on", "off" };
    if (argc != 1) { debug_printf("Usage: monitor <on|off>\r\n"); return; }
    int value = cli_match_prefix(options, 2, argv[0]);
    if (value < 0) { debug_printf("Usage: monitor <on|off>\r\n"); return; }
    settings_set_uart_monitor(value == 0);
    debug_printf("UART monitor: %s\r\n", value == 0 ? "ON" : "OFF");
}

static void handle_light(int argc, char *argv[])
{
    const char *patterns[] = { "hid", "reactive", "white", "breathe", "rainbow", "off" };
    if (argc != 1) {
        debug_printf("Usage: light <hid|reactive|white|breathe|rainbow|off>\r\n");
        return;
    }
    int pattern = cli_match_prefix(patterns, 6, argv[0]);
    if (pattern >= 0) {
        settings_set_light_mode((light_mode_t)pattern);
        debug_printf("Light: %s\r\n", patterns[pattern]);
        return;
    }
    debug_printf("Usage: light <hid|reactive|white|breathe|rainbow|off>\r\n");
}

void commands_init(void)
{
    cli_register("display", handle_display, "Display all settings.");
    cli_register("save", handle_save, "Save config to flash.");
    cli_register("factory", handle_factory, "Reset everything to default.");
    cli_register("mode", handle_mode, "Set CardIO or native mode.");
    cli_register("encrypted", handle_encrypted, "Set ICCx encryption.");
    cli_register("interval", handle_interval, "Set CardIO report interval.");
    cli_register("level", handle_level, "Set light level.");
    cli_register("monitor", handle_monitor, "Toggle debug features.");
    cli_register("light", handle_light, "Turn on/off lights.");
}
