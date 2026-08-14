# Wavepass Pico

RP2040 firmware for using a Konami ICCC Wavepass reader as a USB HID CardIO device, with the aic_pico-compatible HID RGB light output driving six internal WS2812B LEDs through PIO.

This is an independent repository. The implementations were ported after reviewing `CrazyRedMachine/WavepassReader` for the ICCx/ACIO state machine and `whowechina/aic_pico` for the TinyUSB CardIO, light HID descriptor, and PIO WS2812B pattern. Neither reference repository is modified.

## Hardware

The target board is the original Raspberry Pi Pico (RP2040), not Pico 2.

| Pico signal | GPIO | Connect to |
| --- | ---: | --- |
| UART0 TX | GP0 | MAX3232 TTL-side RX |
| UART0 RX | GP1 | MAX3232 TTL-side TX |
| WS2812B data | GP2 | First LED DIN, through a 330 to 470 ohm series resistor |
| VBUS 5 V | VBUS | ICCC 5 V input and WS2812B 5 V |
| Ground | GND | MAX3232, ICCC, and LED ground |

The serial connector on ICCC is RS-232, so it must go through a MAX3232. Do not wire the reader serial pins directly to Pico GPIO. The MAX3232's logic-side supply must be 3.3 V, so its TX output is safe for RP2040 GPIO. UART settings are fixed to the WavepassReader values: 57600 baud, 8 data bits, no parity, 1 stop bit, no flow control.

`GP0` and `GP1` are the simplest adjacent UART0 TX/RX pair on Pico. `GP2` is a separate PIO-capable pin and leaves the UART pair untouched. All three choices are centralized in `src/board_config.h`.

## USB HID

The device exposes two HID interfaces and one independent USB CDC ACM debug serial port:

1. CardIO: report ID 1 for ISO15693 / e-Amusement UID and report ID 2 for FeliCa UID, each with eight bytes. This matches WavepassReader and aic_pico.
2. LED: the aic_pico light report descriptor and output report ID 3. The first three output bytes are RGB and are copied to all six pixels. Its Ordinal usages and RGB string slots are retained (`8..11` and `9..12`).
3. Debug serial: open the `Wavepass Pico Debug` COM port at any terminal setting (USB CDC ignores the baud setting). It reports ICCC connection attempts, successful initialization, communication failures/reconnects, each CardIO HID report with card type and eight-byte UID, and received light RGB values. No game needs to be running to use this port. It is a USB virtual COM port, not GP0/GP1.

SpiceTools / Spice2x can therefore keep using their existing CardIO and light handling. The light interface remains separate from CardIO so adding it does not change CardIO report IDs or payloads.

## Raw UART Bridge Test

Set `ICCX_USB_BRIDGE_MODE` to `1` in `src/board_config.h` for raw transport validation. In this diagnostic mode the firmware leaves HID lighting available, but does not run ACIO or CardIO polling. A second CDC ACM port named `Wavepass Pico ICCC Bridge` forwards every UART0 byte to USB and every byte received from USB to UART0 unchanged. It is the Pico equivalent of the CH340 test path.

Open this bridge COM port in the same application and at the same serial settings that work with CH340 (normally 57600 8N1). Use the separate `Wavepass Pico Debug` COM port only to see the bridge-mode confirmation. After the transport test, set `ICCX_USB_BRIDGE_MODE` to `0` and rebuild to restore native ICCC/CardIO operation.

Set `ICCX_BRIDGE_TRACE` to `1` only while capturing the initialization exchange. The debug port records the first 128 bytes in each direction without adding data to the bridge COM port.

With `ICCX_BRIDGE_TRACE=1`, the Debug COM port also prints each raw bridge chunk as hexadecimal. This is intended to compare the working CH340 byte stream with native ACIO frames.

## ICCx UART behavior

The original Arduino code uses `Serial1.begin(57600)` and blocking `readBytes()` loops. This port deliberately does not map those calls directly:

* RP2040 UART0 is explicitly configured as 57600 8N1 with FIFO enabled and no hardware flow control.
* ACIO bytes are read by a bounded state machine. Native synchronization replays the `00 x525 -> AA x40` preamble captured from the known-working Spice2x/CH340 path, then waits for an ICCC `AA` response; the whole pattern is retried within a 5 s deadline. Normal response bytes have a 1 s deadline.
* ACIO byte escaping, checksum validation, sequence-number generation, node enumeration, version queries, startup, queue-loop initialization, key exchange, cipher evolution, and encrypted-poll CRC validation retain the original protocol flow.
* A compatibility fallback can send node enumeration even when the optional `0xAA` synchronization echo is absent (`ICCX_ALLOW_ENUM_WITHOUT_SYNC`).
* ICCB/ICCC encrypted poll preserves the original 60 ms pre-poll delay. Initialization keeps the original 200 ms queue/key-exchange waits. A failed transaction returns control to the main loop, which retries initialization after 250 ms rather than adding arbitrary delays to successful traffic.
* LED transport uses PIO plus DMA. A six-pixel transfer takes about 180 us on the peripheral, without disabling CPU interrupts or bit-banging the UART.

## Power and signal safety

Six WS2812B pixels can theoretically draw up to about 360 mA at full-white (60 mA each), and ICCC has its own load. The USB configuration advertises 200 mA, but that descriptor does not increase the physical USB power budget. Test with reduced brightness first and use a powered USB hub or a separate regulated 5 V supply if the reader plus LEDs can exceed what the host port and Pico wiring safely provide.

When using separate 5 V power, connect grounds together, do not feed it into Pico `3V3(OUT)`, and avoid back-powering the PC USB port. Put a bulk capacitor (for example 470 to 1000 uF) across the LED 5 V/GND near the first LED. WS2812B at 5 V may not reliably recognize a 3.3 V data-high level in every batch or layout; use a 74AHCT125/74HCT125 level shifter when needed.

## Build in WSL Debian

Source development happens in this Windows repository. WSL is only the build environment.

1. Copy the complete `wavepass-pico` repository from Windows into a normal WSL Debian path.
2. In that copied directory, ensure the existing Pico SDK environment provides `PICO_SDK_PATH`.
3. Run `./build.sh`.
4. Flash `build/wavepass_pico.uf2` while Pico is in BOOTSEL mode.

The script performs an out-of-source CMake build for `PICO_BOARD=pico` and writes all generated artifacts to `build/`.
