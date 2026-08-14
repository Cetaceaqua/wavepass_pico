#include "light.h"

#include "hardware/dma.h"
#include "hardware/pio.h"

#include "board_config.h"
#include "ws2812.pio.h"

static uint32_t pixels[WS2812_COUNT];
static int dma_channel;
static dma_channel_config dma_config;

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
    /* The AIC light report is RGB; physical WS2812B wire order is GRB. */
    uint32_t grb = ((uint32_t)green << 24) | ((uint32_t)red << 16) | ((uint32_t)blue << 8);
    for (unsigned i = 0; i < WS2812_COUNT; i++) pixels[i] = grb;
    if (dma_channel_is_busy(dma_channel)) return;
    dma_channel_configure(dma_channel, &dma_config, &pio0_hw->txf[0], pixels, WS2812_COUNT, true);
}
