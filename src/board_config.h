#ifndef BOARD_CONFIG_H
#define BOARD_CONFIG_H

#include "hardware/uart.h"

/* RP2040 UART0 is available on this adjacent header-pin pair. */
#define ICCX_UART uart0
#define ICCX_UART_TX_PIN 0
#define ICCX_UART_RX_PIN 1
#define ICCX_UART_BAUDRATE 57600

/* 1: raw UART0 <-> USB CDC bridge for ICCC transport validation. */
#define ICCX_USB_BRIDGE_MODE 0

/* Captured from the known-working Spice2x/CH340 initialization sequence. */
#define ICCX_SYNC_ZERO_COUNT 525
#define ICCX_SYNC_AA_COUNT 40


/* Some ICCC/firmware revisions accept ACIO commands without the AA echo. */
#define ICCX_ALLOW_ENUM_WITHOUT_SYNC 1

/* Log raw bridge chunks on the separate debug CDC for protocol comparison. */
#define ICCX_BRIDGE_TRACE 0

/* ICCC uses the encrypted FeliCa-capable protocol by default. */
#define ICCX_ENCRYPTED_DEFAULT true

/* A single daisy chain of six WS2812B pixels. */
#define WS2812_PIN 2
#define WS2812_COUNT 6

#define USB_VID 0xcaff
/* Bumped when CDC debug was added so Windows does not reuse HID-only cache. */
#define USB_PID 0x400e

#endif
