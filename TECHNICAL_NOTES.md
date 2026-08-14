# Wavepass Pico Technical Notes

This document records implementation details for contributors and hardware
debugging. For installation and normal use, see [README.md](README.md).

## Scope and References

Wavepass Pico is an independent RP2040 firmware project. It was implemented
after reviewing:

- [CrazyRedMachine/WavepassReader](https://github.com/CrazyRedMachine/WavepassReader)
  for the ICCx/ACIO protocol and reader state machine.
- [whowechina/aic_pico](https://github.com/whowechina/aic_pico) for TinyUSB
  CardIO reports, HID light reports, CLI structure, Flash persistence, and PIO
  WS2812B handling.

Neither reference repository is modified by this project.

## Pico Resource Assignment

`src/board_config.h` centralizes all board-specific values:

- UART0 uses GP0 for TX and GP1 for RX. They are the simplest adjacent UART0
  pin pair on the original Pico header.
- GP2 drives the first WS2812B DIN through PIO0 state machine 0.
- The UART is fixed at 57600 baud, 8 data bits, no parity, one stop bit, no
  hardware flow control, with its FIFO enabled.
- The LED chain has six pixels.

## USB Topology

The composite device exposes two HID interfaces and two CDC ACM interfaces:

| Interface | Purpose |
| --- | --- |
| HID 0 | CardIO: report 1 for ISO15693 and report 2 for FeliCa, eight UID bytes each. |
| HID 1 | Light output: report 3, with RGB in its first three output bytes. |
| CDC 0 | Interactive CLI and diagnostic output. |
| CDC 1 | ICCx Native Port used only in Native mode. |

The CardIO reports and the light report descriptor retain the aic_pico usage
pages, report IDs, and RGB control layout. This keeps existing SpiceTools and
Spice2x CardIO/light bindings compatible. No USB keyboard or NKRO HID interface
is declared.

## ICCx and ACIO Transport

The port intentionally does not treat RP2040 UART as a direct replacement for
Arduino `Serial1`. ACIO receive operations use bounded polling and continue to
service TinyUSB and the CLI while waiting for serial data.

- Synchronization replays the working serial preamble: `00` repeated 525 times,
  followed by `AA` repeated 40 times.
- ICCC must return an `AA` synchronization byte within the five-second
  synchronization deadline. There is no enumeration-without-synchronization
  fallback.
- Individual ACIO response bytes use a one-second deadline.
- Escaping, checksum validation, sequence numbers, node enumeration, version
  requests, startup, queue-loop initialization, key exchange, cipher evolution,
  and encrypted-poll CRC validation preserve the WavepassReader flow.
- Encrypted ICCB/ICCC polling retains the 60 ms pre-poll delay. Queue-loop and
  key-exchange initialization retains the original 200 ms delays.
- A failed transaction marks the reader offline and retries initialization after
  250 ms rather than adding arbitrary delay to successful traffic.

The ICCx state packet layout retains keypad fields for protocol compatibility,
but the optional reader keypad is not initialized, processed, or exposed as a
USB keyboard.

## Native Bridge

Native mode bypasses local ACIO/CardIO polling. CDC interface 1 forwards UART0
bytes to the host and host bytes to UART0 without parsing, escaping, or line
ending conversion. Its behavior was validated against a CH340 serial-adapter
path. Switching modes drains UART input and clears the bridge FIFO so stale
bytes are not exposed after a later switch.

`monitor on` prints hexadecimal protocol and bridge traces to the separate CLI
port. It never inserts data into the Native Port stream.

## LED Transport

The WS2812B PIO program follows the Raspberry Pi Pico SDK WS2812 example. DMA
feeds PIO0 TX FIFO without bit-banging or disabling interrupts. Light rendering
is limited to roughly 62.5 Hz to avoid repeatedly starting DMA from the main
loop; a six-pixel transfer itself takes about 180 us on the peripheral.

HID mode writes the host RGB value to all pixels. The local patterns are white,
white breathing, a moving six-pixel rainbow, off, and Reactive mode. Reactive
mode displays idle-level white with no card and active-level rainbow while a
card is present. Local brightness levels do not scale host-provided HID RGB
values.

## CLI and Persistence

The CLI registration and final-Flash-sector page rotation pattern are adapted
from aic_pico. The settings block holds the selected application mode,
encryption flag, report interval, monitor state, local light levels, and local
light pattern.

Configuration changes request a save after five seconds. `save` forces an
immediate attempt and `factory` restores defaults then saves them. Settings are
stored across pages in the final RP2040 Flash sector. The in-memory saved
snapshot advances only after a successful Flash program operation; a failed
write remains pending for a later retry.
