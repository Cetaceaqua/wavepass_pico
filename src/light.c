#include "light.h"

#include "hardware/dma.h"
#include "hardware/pio.h"
#include "pico/stdlib.h"

#include "board_config.h"
#include "settings.h"
#include "ws2812.pio.h"

static uint32_t pixels[WS2812_COUNT];
static int dma_channel;
static dma_channel_config dma_config;
static uint8_t hid_red;
static uint8_t hid_green;
static uint8_t hid_blue;

static uint8_t scale(uint8_t value, uint8_t level)
{
    return (uint8_t)(((uint16_t)value * level) / 255u);
}

static void write_rgb(uint8_t red, uint8_t green, uint8_t blue, uint8_t level)
{
    if (dma_channel_is_busy(dma_channel)) return;
    uint32_t grb = ((uint32_t)scale(green, level) << 24) |
                   ((uint32_t)scale(red, level) << 16) |
                   ((uint32_t)scale(blue, level) << 8);
    for (unsigned i = 0; i < WS2812_COUNT; i++) pixels[i] = grb;
    dma_channel_configure(dma_channel, &dma_config, &pio0_hw->txf[0], pixels, WS2812_COUNT, true);
}

static void wheel(uint8_t position, uint8_t *red, uint8_t *green, uint8_t *blue)
{
    uint8_t sector = position / 43u;
    uint8_t offset = (uint8_t)((position % 43u) * 6u);
    switch (sector) {
        case 0: *red = 255; *green = offset; *blue = 0; break;
        case 1: *red = (uint8_t)(255u - offset); *green = 255; *blue = 0; break;
        case 2: *red = 0; *green = 255; *blue = offset; break;
        case 3: *red = 0; *green = (uint8_t)(255u - offset); *blue = 255; break;
        case 4: *red = offset; *green = 0; *blue = 255; break;
        default: *red = 255; *green = 0; *blue = (uint8_t)(255u - offset); break;
    }
}

static void write_rainbow(uint8_t position, uint8_t level)
{
    if (dma_channel_is_busy(dma_channel)) return;
    for (unsigned i = 0; i < WS2812_COUNT; i++) {
        uint8_t red;
        uint8_t green;
        uint8_t blue;
        wheel((uint8_t)(position + i * (256u / WS2812_COUNT)), &red, &green, &blue);
        pixels[i] = ((uint32_t)scale(green, level) << 24) |
                    ((uint32_t)scale(red, level) << 16) |
                    ((uint32_t)scale(blue, level) << 8);
    }
    dma_channel_configure(dma_channel, &dma_config, &pio0_hw->txf[0], pixels, WS2812_COUNT, true);
}

void light_init(void)
{
    uint offset = pio_add_program(pio0, &ws2812_program);
    ws2812_program_init(pio0, 0, offset, WS2812_PIN, 800000.0f);
    dma_channel = dma_claim_unused_channel(true);
    dma_config = dma_channel_get_default_config(dma_channel);
    channel_config_set_transfer_data_size(&dma_config, DMA_SIZE_32);
    channel_config_set_read_increment(&dma_config, true);
    channel_config_set_dreq(&dma_config, DREQ_PIO0_TX0);
    light_set_rgb(0, 0, 0);
}

void light_set_rgb(uint8_t red, uint8_t green, uint8_t blue)
{
    hid_red = red;
    hid_green = green;
    hid_blue = blue;
    if (settings_light_mode() == LIGHT_MODE_HID) {
        write_rgb(red, green, blue, 255);
    }
}

void light_update(void)
{
    static uint32_t last_update;
    light_mode_t mode = settings_light_mode();
    uint32_t now = time_us_32();
    if (now - last_update < 16000u) return;
    last_update = now;
    bool card_present = settings_card_present();
    uint8_t level = 255;
    uint8_t red = 0;
    uint8_t green = 0;
    uint8_t blue = 0;

    if (mode == LIGHT_MODE_HID) {
        red = hid_red;
        green = hid_green;
        blue = hid_blue;
    } else if (mode == LIGHT_MODE_REACTIVE) {
        if (card_present) {
            level = settings_light_active_level();
            mode = LIGHT_MODE_RAINBOW;
        } else {
            level = settings_light_idle_level();
            red = green = blue = 255;
        }
    }
    if (mode == LIGHT_MODE_WHITE) {
        red = green = blue = 255;
    } else if (mode == LIGHT_MODE_BREATHE) {
        uint8_t phase = (uint8_t)(now / 8000u);
        uint8_t envelope = phase < 128u ? (uint8_t)(phase * 2u) : (uint8_t)((255u - phase) * 2u);
        level = scale(level, envelope);
        red = green = blue = 255;
    } else if (mode == LIGHT_MODE_RAINBOW) {
        /* Six fixed phase offsets make the strip a moving rainbow, not a
         * single color. 25 ms per step gives a 6.4 s full cycle. */
        write_rainbow((uint8_t)(now / 25000u), level);
        return;
    } else if (mode == LIGHT_MODE_OFF) {
        level = 0;
    }
    write_rgb(red, green, blue, level);
}
