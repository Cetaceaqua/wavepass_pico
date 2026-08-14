/* Adapted from aic_pico/src/save.c. Config is stored in the last Flash sector. */
#include "save.h"

#include <string.h>

#include "hardware/flash.h"
#include "hardware/sync.h"
#include "pico/error.h"
#include "pico/flash.h"
#include "pico/multicore.h"
#include "pico/stdlib.h"

#include "debug.h"

#define MAX_MODULES 8
#define SAVE_TIMEOUT_US 5000000u
#define SAVE_SECTOR_OFFSET (PICO_FLASH_SIZE_BYTES - FLASH_SECTOR_SIZE)

typedef struct __attribute__((packed)) {
    uint32_t magic;
    uint8_t data[FLASH_PAGE_SIZE - 4];
} page_t;

static struct {
    size_t size;
    size_t offset;
    void (*after_load)(void);
} modules[MAX_MODULES];
static int module_num;
static uint32_t save_magic;
static page_t old_data;
static page_t new_data;
static page_t default_data;
static int data_page = -1;
static bool requesting_save;
static uint64_t requesting_time;
static bool last_save_success = true;

static void do_write(void *parameter)
{
    (void)parameter;
    if (data_page == 0) flash_range_erase(SAVE_SECTOR_OFFSET, FLASH_SECTOR_SIZE);
    flash_range_program(SAVE_SECTOR_OFFSET + data_page * FLASH_PAGE_SIZE,
                        (const uint8_t *)&new_data, FLASH_PAGE_SIZE);
}

static const page_t *get_page(int page)
{
    return (const page_t *)(XIP_BASE + SAVE_SECTOR_OFFSET + page * FLASH_PAGE_SIZE);
}

static void load_default(void)
{
    new_data = default_data;
    new_data.magic = save_magic;
    debug_event_printf("Load default settings.\r\n");
}

static void save_load(void)
{
    for (unsigned i = 0; i < FLASH_SECTOR_SIZE / FLASH_PAGE_SIZE; i++) {
        if (get_page(i)->magic != save_magic) break;
        data_page = i;
    }
    if (data_page < 0) {
        load_default();
        save_request(false);
        return;
    }
    old_data = *get_page(data_page);
    new_data = old_data;
    debug_event_printf("Flash settings loaded (page %d).\r\n", data_page);
}

void save_init(uint32_t magic)
{
    save_magic = magic;
    save_load();
    save_loop();
    for (int i = 0; i < module_num; i++) modules[i].after_load();
}

void *save_alloc(size_t size, const void *defaults, void (*after_load)(void))
{
    if (module_num >= MAX_MODULES) return NULL;
    size_t offset = module_num == 0 ? 0 : modules[module_num - 1].offset + modules[module_num - 1].size;
    if (offset + size > sizeof(default_data.data)) return NULL;
    modules[module_num].size = size;
    modules[module_num].offset = offset;
    modules[module_num].after_load = after_load;
    module_num++;
    memcpy(default_data.data + offset, defaults, size);
    return new_data.data + offset;
}

void save_request(bool immediately)
{
    if (!requesting_save) {
        requesting_save = true;
        new_data.magic = save_magic;
        requesting_time = time_us_64();
        debug_event_printf("Save requested.\r\n");
    }
    if (immediately) {
        /* Preserve aic_pico's delayed-save mechanism while making `save`
         * immediate even during the first five seconds after boot. */
        requesting_time = time_us_64() - SAVE_TIMEOUT_US - 1u;
        save_loop();
    }
}

bool save_pending(void) { return requesting_save; }
bool save_last_success(void) { return last_save_success; }

void save_loop(void)
{
    if (!requesting_save || time_us_64() - requesting_time <= SAVE_TIMEOUT_US) return;
    requesting_save = false;
    if (memcmp(&old_data, &new_data, sizeof(old_data)) == 0) return;
    data_page = (data_page + 1) % (FLASH_SECTOR_SIZE / FLASH_PAGE_SIZE);
    debug_event_printf("Program Flash page %d...\r\n", data_page);
    if (flash_safe_execute(do_write, NULL, 1000) == PICO_OK) {
        old_data = new_data;
        last_save_success = true;
        debug_event_printf("Program Flash done.\r\n");
    } else {
        last_save_success = false;
        debug_event_printf("Program Flash failed.\r\n");
        save_request(false);
    }
}
