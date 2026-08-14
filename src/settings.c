/* Settings module using the aic_pico save allocator. */
#include "settings.h"

#include <string.h>

#include "board_config.h"
#include "save.h"

typedef struct {
    app_mode_t mode;
    bool encrypted;
    uint32_t card_interval_ms;
    bool uart_monitor;
    uint8_t light_idle;
    uint8_t light_active;
    light_mode_t light_mode;
} saved_settings_t;

static const saved_settings_t defaults = {
    .mode = ICCX_USB_BRIDGE_MODE ? APP_MODE_NATIVE : APP_MODE_CARDIO,
    .encrypted = ICCX_ENCRYPTED_DEFAULT,
    .card_interval_ms = 3000,
    .uart_monitor = false,
    .light_idle = 24,
    .light_active = 128,
    .light_mode = LIGHT_MODE_HID,
};
static saved_settings_t *saved;
static bool reader_restart;
static bool reader_connected;
static bool card_present;
static uint8_t no_card_samples;
static uint8_t last_card_type;
static uint8_t last_card_uid[8];

static void settings_loaded(void)
{
    if (saved->mode != APP_MODE_CARDIO && saved->mode != APP_MODE_NATIVE) saved->mode = defaults.mode;
    if (saved->card_interval_ms < 250 || saved->card_interval_ms > 60000) {
        saved->card_interval_ms = defaults.card_interval_ms;
    }
    if (saved->light_mode > LIGHT_MODE_OFF) {
        saved->light_idle = defaults.light_idle;
        saved->light_active = defaults.light_active;
        saved->light_mode = defaults.light_mode;
    }
}

void settings_init(void)
{
    saved = save_alloc(sizeof(*saved), &defaults, settings_loaded);
    /* Bump the save format after adding light settings and card state. */
    save_init(0x5750434eu);
}

app_mode_t settings_mode(void) { return saved->mode; }
bool settings_encrypted(void) { return saved->encrypted; }
uint32_t settings_card_interval_ms(void) { return saved->card_interval_ms; }
bool settings_uart_monitor(void) { return saved->uart_monitor; }
bool settings_reader_connected(void) { return reader_connected; }

bool settings_set_mode(app_mode_t mode)
{
    if (mode != APP_MODE_CARDIO && mode != APP_MODE_NATIVE) return false;
    if (saved->mode != mode) {
        saved->mode = mode;
        reader_restart = true;
        save_request(false);
    }
    return true;
}

bool settings_set_encrypted(bool encrypted)
{
    if (saved->encrypted != encrypted) {
        saved->encrypted = encrypted;
        reader_restart = true;
        save_request(false);
    }
    return true;
}

bool settings_set_card_interval_ms(uint32_t interval_ms)
{
    if (interval_ms < 250 || interval_ms > 60000) return false;
    if (saved->card_interval_ms != interval_ms) {
        saved->card_interval_ms = interval_ms;
        save_request(false);
    }
    return true;
}

void settings_set_uart_monitor(bool enabled)
{
    if (saved->uart_monitor != enabled) {
        saved->uart_monitor = enabled;
        save_request(false);
    }
}

bool settings_take_reader_restart(void)
{
    bool requested = reader_restart;
    reader_restart = false;
    return requested;
}

void settings_set_reader_connected(bool connected) { reader_connected = connected; }
bool settings_is_dirty(void) { return save_pending(); }
bool settings_save(void)
{
    save_request(true);
    return !save_pending() && save_last_success();
}

void settings_factory_reset(void)
{
    *saved = defaults;
    reader_restart = true;
    save_request(true);
}

uint8_t settings_light_idle_level(void) { return saved->light_idle; }
uint8_t settings_light_active_level(void) { return saved->light_active; }

bool settings_set_light_levels(uint8_t idle, uint8_t active)
{
    if (saved->light_idle == idle && saved->light_active == active) return true;
    saved->light_idle = idle;
    saved->light_active = active;
    save_request(false);
    return true;
}

light_mode_t settings_light_mode(void) { return saved->light_mode; }

bool settings_set_light_mode(light_mode_t mode)
{
    if (mode > LIGHT_MODE_OFF) return false;
    if (saved->light_mode != mode) {
        saved->light_mode = mode;
        save_request(false);
    }
    return true;
}

void settings_set_last_card(uint8_t type, const uint8_t uid[8])
{
    last_card_type = type;
    memcpy(last_card_uid, uid, sizeof(last_card_uid));
    card_present = true;
    no_card_samples = 0;
}

void settings_note_no_card(void)
{
    /* ICCC can transiently report no card between valid ISO15693 polls. */
    if (no_card_samples < 5) no_card_samples++;
    if (no_card_samples >= 5) {
        card_present = false;
        last_card_type = 0;
        memset(last_card_uid, 0, sizeof(last_card_uid));
    }
}

bool settings_card_present(void) { return card_present; }

bool settings_get_last_card(uint8_t *type, uint8_t uid[8])
{
    if (last_card_type == 0) return false;
    *type = last_card_type;
    memcpy(uid, last_card_uid, sizeof(last_card_uid));
    return true;
}
