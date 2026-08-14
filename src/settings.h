#ifndef SETTINGS_H
#define SETTINGS_H

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    APP_MODE_CARDIO,
    APP_MODE_NATIVE,
} app_mode_t;

typedef enum {
    LIGHT_MODE_HID,
    LIGHT_MODE_REACTIVE,
    LIGHT_MODE_WHITE,
    LIGHT_MODE_BREATHE,
    LIGHT_MODE_RAINBOW,
    LIGHT_MODE_OFF,
} light_mode_t;

void settings_init(void);
app_mode_t settings_mode(void);
bool settings_set_mode(app_mode_t mode);
bool settings_encrypted(void);
bool settings_set_encrypted(bool encrypted);
uint32_t settings_card_interval_ms(void);
bool settings_set_card_interval_ms(uint32_t interval_ms);
bool settings_uart_monitor(void);
void settings_set_uart_monitor(bool enabled);
bool settings_take_reader_restart(void);
void settings_set_reader_connected(bool connected);
bool settings_reader_connected(void);
bool settings_save(void);
void settings_factory_reset(void);
bool settings_is_dirty(void);
uint8_t settings_light_idle_level(void);
uint8_t settings_light_active_level(void);
bool settings_set_light_levels(uint8_t idle, uint8_t active);
light_mode_t settings_light_mode(void);
bool settings_set_light_mode(light_mode_t mode);
void settings_set_last_card(uint8_t type, const uint8_t uid[8]);
void settings_note_no_card(void);
bool settings_card_present(void);
bool settings_get_last_card(uint8_t *type, uint8_t uid[8]);

#endif
