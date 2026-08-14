#include "usb_descriptors.h"

#include <stdio.h>
#include <string.h>

#include "pico/unique_id.h"
#include "tusb.h"

#include "board_config.h"

static const tusb_desc_device_t device_descriptor = {
    .bLength = sizeof(tusb_desc_device_t), .bDescriptorType = TUSB_DESC_DEVICE,
    .bcdUSB = 0x0200, .bDeviceClass = 0, .bDeviceSubClass = 0, .bDeviceProtocol = 0,
    .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE, .idVendor = USB_VID, .idProduct = USB_PID,
    .bcdDevice = 0x0102, .iManufacturer = 1, .iProduct = 2, .iSerialNumber = 3,
    .bNumConfigurations = 1,
};

uint8_t const *tud_descriptor_device_cb(void) { return (uint8_t const *)&device_descriptor; }

static const uint8_t report_cardio[] = { REPORT_DESC_CARDIO };
static const uint8_t report_light[] = { REPORT_DESC_LIGHT };

uint8_t const *tud_hid_descriptor_report_cb(uint8_t interface)
{
    if (interface == 0) return report_cardio;
    if (interface == 1) return report_light;
    return NULL;
}

enum { ITF_CARDIO, ITF_LIGHT, ITF_DEBUG, ITF_DEBUG_DATA,
       ITF_BRIDGE, ITF_BRIDGE_DATA, ITF_TOTAL };
#define CONFIG_TOTAL_LEN (TUD_CONFIG_DESC_LEN + TUD_HID_DESC_LEN * 2 + TUD_CDC_DESC_LEN * 2)
static const uint8_t configuration_descriptor[] = {
    TUD_CONFIG_DESCRIPTOR(1, ITF_TOTAL, 0, CONFIG_TOTAL_LEN, TUSB_DESC_CONFIG_ATT_REMOTE_WAKEUP, 200),
    TUD_HID_DESCRIPTOR(ITF_CARDIO, 4, HID_ITF_PROTOCOL_NONE, sizeof(report_cardio), 0x81, 64, 1),
    TUD_HID_DESCRIPTOR(ITF_LIGHT, 5, HID_ITF_PROTOCOL_NONE, sizeof(report_light), 0x82, 64, 4),
    TUD_CDC_DESCRIPTOR(ITF_DEBUG, 6, 0x83, 8, 0x04, 0x84, 64),
    TUD_CDC_DESCRIPTOR(ITF_BRIDGE, 7, 0x85, 8, 0x06, 0x86, 64),
};

uint8_t const *tud_descriptor_configuration_cb(uint8_t index)
{
    (void)index;
    return configuration_descriptor;
}

static char serial_number[17];
static const char *strings[] = {
    (const char[]){0x09, 0x04}, "Wavepass Pico", "Wavepass Pico", serial_number,
    "Wavepass Pico", "Wavepass Pico", "Wavepass Pico CLI Port", "Wavepass Pico ICCx Native Port", "", "Red", "Green", "Blue",
};

uint16_t const *tud_descriptor_string_cb(uint8_t index, uint16_t langid)
{
    (void)langid;
    static uint16_t descriptor[64];
    if (index == 0) {
        descriptor[1] = 0x0409;
        descriptor[0] = (TUSB_DESC_STRING << 8) | 4;
        return descriptor;
    }
    if (index == 3) {
        pico_unique_board_id_t id;
        uint64_t serial;
        pico_get_unique_board_id(&id);
        memcpy(&serial, &id, sizeof(serial));
        snprintf(serial_number, sizeof(serial_number), "%016llx", (unsigned long long)serial);
    }
    const char *source = index < sizeof(strings) / sizeof(strings[0]) ? strings[index] : "Unknown";
    size_t length = strlen(source);
    if (length > 63) length = 63;
    for (size_t i = 0; i < length; i++) descriptor[1 + i] = source[i];
    descriptor[0] = (TUSB_DESC_STRING << 8) | (uint16_t)(2 * length + 2);
    return descriptor;
}
