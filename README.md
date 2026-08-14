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

The device exposes two HID interfaces and two independent USB CDC ACM serial ports:

1. CardIO: report ID 1 for ISO15693 / e-Amusement UID and report ID 2 for FeliCa UID, each with eight bytes. This matches WavepassReader and aic_pico.
2. LED: the aic_pico light report descriptor and output report ID 3. The first three output bytes are RGB and are copied to all six pixels. Its Ordinal usages and RGB string slots are retained (`8..11` and `9..12`).
3. CLI serial: open the `Wavepass Pico CLI Port` at any terminal setting (USB CDC ignores the baud setting). It is an interactive command port modeled on aic_pico's CLI rather than a print-only debug port. No game needs to be running to use this port. It is a USB virtual COM port, not GP0/GP1.
4. Native serial: `Wavepass Pico ICCx Native Port` is normally idle. Select native mode from the CLI when a transparent CH340-equivalent UART port is needed.

SpiceTools / Spice2x can therefore keep using their existing CardIO and light handling. The light interface remains separate from CardIO so adding it does not change CardIO report IDs or payloads.

## CLI and runtime settings

Connect a Chromium-based Web Serial Terminal to `Wavepass Pico CLI Port`, press Enter, then run `help`. The aic_pico-compatible terminal is available at [iidx_pico CLI Tool](https://whowechina.github.io/iidx_pico/Tools/cli_tool.html). The terminal must assert DTR; browser serial terminals normally do this when connecting. Commands are ASCII and accept CRLF or LF.

| Command | Function |
| --- | --- |
| `display` | Displays system, light, reader, detected-card, and saved-settings information. |
| `mode cardio` / `mode native` | Selects CardIO operation or the transparent native CDC/UART serial port. |
| `encrypted on` / `encrypted off` | Selects the encrypted or plaintext native ICCx protocol. |
| `interval 250..60000` | Sets the minimum interval between repeated HID reports for a held card. |
| `monitor on` / `monitor off` | Enables/disables protocol, HID, Flash, and UART diagnostic logs. When disabled, the CLI remains quiet except for command echo/results. In native mode it also shows UART-to-USB / USB-to-UART chunks. Monitoring does not insert or remove UART bytes. |
| `light hid|reactive|white|breathe|rainbow|off` | Selects HID lighting, reactive lighting, constant white, white breathing, rainbow animation, or off. |
| `level <idle> <active>` | Sets reactive-mode white idle and rainbow active brightness levels from 0 to 255. |
| `save` | Stores the current runtime settings in the final Pico Flash sector. |
| `factory` | Restores default settings and saves them immediately. |
| `update` | Enters the RP2040 BOOTSEL USB drive. |

`?` is the CLI help command. The initial settings use CardIO mode, encrypted ICCC protocol, a 3000 ms report interval, HID lighting, and monitoring disabled. The command framework and the final-Flash-sector page rotation scheme are adapted directly from aic_pico; settings changes schedule a Flash save after five seconds, while `save` requests it immediately. `factory` restores defaults and requests an immediate save.

## Raw UART Bridge Test

Run `mode native` from the CLI for raw transport validation. In this diagnostic mode the firmware leaves HID lighting available, but does not run ACIO or CardIO polling. The second CDC ACM port named `Wavepass Pico ICCx Native Port` forwards every UART0 byte to USB and every byte received from USB to UART0 unchanged. It is the Pico equivalent of the CH340 test path. `ICCX_USB_BRIDGE_MODE` remains the compile-time default used on first boot or after `factory`, but no rebuild is required for normal mode changes.

Open this native serial COM port in the same application and at the same serial settings that work with CH340 (normally 57600 8N1). Use the separate `Wavepass Pico CLI Port` for confirmation or `monitor on`; use `mode cardio` to restore ICCC/CardIO operation.

Use `monitor on` only while capturing the initialization exchange. The CLI prints every chunk in each direction without adding data to the bridge COM port. It is intended to compare the working CH340 byte stream with native ACIO frames.

## ICCx UART behavior

The original Arduino code uses `Serial1.begin(57600)` and blocking `readBytes()` loops. This port deliberately does not map those calls directly:

* RP2040 UART0 is explicitly configured as 57600 8N1 with FIFO enabled and no hardware flow control.
* ACIO bytes are read by a bounded state machine. Native synchronization replays the `00 x525 -> AA x40` preamble captured from the known-working Spice2x/CH340 path, then waits for an ICCC `AA` response; the whole pattern is retried within a 5 s deadline. Normal response bytes have a 1 s deadline.
* ACIO byte escaping, checksum validation, sequence-number generation, node enumeration, version queries, startup, queue-loop initialization, key exchange, cipher evolution, and encrypted-poll CRC validation retain the original protocol flow.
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
