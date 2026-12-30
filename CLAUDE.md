# CLAUDE.md

Firmware examples for ST's B-L475E-IOT01A Discovery kit (STM32L475VG), on
the drivers of [cgriffis46/Claude-iTransport](https://github.com/cgriffis46/Claude-iTransport).
Owner: cgriffis46. Made on 2026-12-08, when the board's bring-up had grown
past an example of iNetTransport (the owner's choice and name).

Claude-iTransport's CLAUDE.md holds the rules these follow: its Three Laws
of Firmware (never optimistically safe; ask before a significant design
fork; never block, never spin, every wait has a timeout; no vendor header
beyond hw/<platform>) and its working principles (verify against the real
thing and say what isn't verified, inject don't own, explicit polling, no
dynamic allocation in core classes where practical). It also holds the
record of these examples up to the move: its sections "iNetTransport: the
ISM43362", "TLS client and AWS IoT Core", "the QSPI flash", "the web HMI on
the QSPI flash", "the data log, sensors and time", "Wi-Fi scan, stores and
the console", and iRadio's "simulated Davis ISS". New notes go here.

## Layout

```
b_l475e_iot01a_bringup/   FreeRTOS + CMSIS-RTOS2 (CMake, and a CubeIDE CMake project)
b_l475e_iot01a_st_trace/  ST's WiFi_HTTP_Server, unchanged, traced by --wrap
ism43362_backup/          bare metal: USART1 <-> USART3 to the Wi-Fi module's ROM bootloader
l475_davis_iss/           bare metal: the SPIRIT1 as a Davis VP2 ISS
lib/Claude-iTransport/    Claude-iTransport's modules, copied by the sync script
lib/littlefs/             LittleFS v2.9.3, copied unchanged
```

## The copied drivers

- `lib/Claude-iTransport` is a copy, never edited here: fix a driver in
  Claude-iTransport (where its host tests run), then
  `sh sync_from_claude_itransport.sh /path/to/Claude-iTransport` and commit
  the result with the new `SOURCE.txt`. The copy keeps Claude-iTransport's
  layout, so each example's CMake sets `REPO` to `../lib/Claude-iTransport`
  and uses the same paths as before the move.
- The script copies the tracked files of iTransport, iNetTransport, isensor,
  iDisplay, iAuth, iRadio and iWeather, leaving out every `test/`,
  `tests/`, `examples/` and `lib/` folder, plus the L432 bring-up's
  `services.cpp`/`services.h` (the L475 bring-up's echo service; its other
  `Core/Inc` headers are the L475's own, found first).
- The bring-up's `web.cpp` and `resetlog.cpp` are tested in Claude-iTransport
  (`BringupWeb_test`, iNetTransport), from a checkout of this repository
  next to Claude-iTransport's (`../STM32_L475_Examples`) or
  `-DL475_EXAMPLES_DIR`. Run it after changing either file.
- After a sync, build every example (below) before committing.

## Building

ST's files come from the STM32CubeL4 package (`~/STM32Cube/Repository`, the
newest, or `-DSTM32CUBE_L4_DIR`; or each part: `STM32_HAL_DIR`,
`STM32_CMSIS_DIR`, `STM32_DEVICE_DIR`, `FREERTOS_DIR`, and for the trace
`ST_BSP_DIR`, `ST_WIFI_APPS_DIR`). Here (no CubeL4 package): ST's
stm32l4xx_hal_driver, cmsis_device_l4, CMSIS_5 5.9.0 (`.../CMSIS/Core`),
stm32_mw_freertos v10.3.1_20230818 (`.../Source`), and a sparse clone of
STM32CubeL4 with its BSP submodules for the trace; xPack GCC 14.2.1-1.1.

```bash
cmake -S b_l475e_iot01a_bringup -B build/bringup -G "Unix Makefiles" -DWIFI_SSID=test -DWIFI_PASS=notreal123
```

A throwaway network as above for size checks (without one, and without
LittleFS, the linker drops the network steps). Never a real network in a
command that is logged or committed. Code is C++14 (`-std=gnu++14
-fno-exceptions -fno-rtti`), as STM32CubeIDE builds it.

Last verified (2026-12-08, synced from Claude-iTransport d059f44, the setup
access point added): the bring-up 219 KB of flash, 73.2 KB of SRAM1 and all
32 KB of SRAM2; `l475_davis_iss` and the ST trace 35.8 KB of flash each; no warnings
but `services.cpp`'s known one on FreeRTOS 10.3.1. Not opened in
STM32CubeIDE here; not run on the board after the move.

## The setup access point (2026-12-08)

The owner's plan for Wi-Fi set-up: a captive portal on the board's own access
point, started by a person at the box (holding a button), plain HTTP inside
WPA2, the AP's password random per device, `/etc/wifi` and `/etc/users` kept
as files (factory reset erases them), the first admin made at the USB
terminal. First step, in the bring-up: B1 held `AP_HOLD_MS` (5 s; its EXTI
wakes `wifisetup.cpp`'s thread, which times the hold and debounces the
release by a second read 30 ms on) or `wifi ap` starts the access point
through `xWifi::startAccessPoint()`; a UDP echo on port 7 is the module's
responder (socket 3). The password is made once a boot and kept in RAM; on
the flash and printed for a label is the next step. Not run on the board:
B1's pin and level (PC13, low pressed) are from ST's BSP, the access point
and UDP behaviour from ST's and Zephyr's code (see Claude-iTransport's
ISM43362 notes).

## The snow gauge (2026-12-30)

The owner's plan: a time-of-flight snow gauge, starting with the board's own
VL53L0X (I2C2 0x29, XSHUT PC6, GPIO1 PC7 unused: from UM2153 and MB1297's
schematic, whose pull-ups go to 3.3 V, so `io_2v8`). The bring-up reads and
logs a distance only. The mount, the owner's choice (2026-12-30): a separate
sensor on a low arm, the L475 dry in the Stevenson screen (too high for a
VL53L0X in daylight, by general knowledge); the board's own VL53L0X is for
trying the idea out. The sensor to begin with is the owner's Adafruit
VL53L0X breakout, on a cable to I2C1 (`TOF_REMOTE`: D15/D14, XSHUT D2; the
board's own then stays in reset). Not decided: whether the arm keeps I2C or
gets an RS485 head as the wind vane's, how the bare-ground distance is set
and kept, and where the depth is worked out.

## The Wi-Fi module's backup (2026-12-17)

`ism43362_backup` (the owner's request: a backup of the module's firmware before
any update). From UM2153 Rev 5 and ST's schematic pack (the owner's copies, not
in the repository): PB12 is ISM43362-BOOT0, PE8 its reset, PD8/PD9 (USART3)
INTERNAL-UART3 to the module's UART. The program resets the module with BOOT0
high and relays USART1 (the ST-LINK's COM port) to USART3 at 115200 8E1;
`HOST_8N1` for a COM port that won't pass parity. Read only: the README warns
against every tool option that writes, erases or removes readout protection
(which mass-erases). The bring-up never drives PB12 and its module has booted
its own firmware for weeks, so BOOT0 is held low on the board or module (an
inference). The images read are Inventek's: never in a repository. Not run on
the board.

## Modbus TCP (2026-12-19)

The owner's choice (2026-12-15): our own server on the L475, reads only,
because Modbus TCP has no authentication; never map a safety output.
`modbus.cpp` serves bringup.cpp's `xTagTable` through `ModbusTagMap` (its
map and register list in the file's header comment) with one
`xModbusTcpServer` on port 502. Sockets: the UDP responder holds 3; web, Modbus
and the time client share the other three, so nothing else may listen
without dropping one of them. Writes to the map would need Modbus/TCP
Security (TLS on 802, client certificates): not here.
On the board (2026-12-19, images 1219a to 1219c) Modbus alone answered
reads, but with the web server listening too the ISM43362 (C3.5.2.7) gave
each new connection to whichever server's P? asked first: Modbus clients got
HTTP answers, the Modbus server got browsers' requests, and once one
connection was shown on both sockets, served and let go twice, after which
the module took no TCP connection for minutes. So `MODBUS_TCP` is off by
default: one TCP server at a time on this module firmware. The driver's
`doubleClaimMs` guard resets the module when it sees one connection on two
sockets; it doesn't stop the crossing.

## Plans (the owner's, 2026-12-08)

- Dropped 2026-12-17 (the owner's): the SparkFun Weather Shield (DEV-13956, V12)
  won't go on this board; it's meant for an Arduino UNO Q instead. Its
  schematic showed two 5 V hazards for 3.3 V logic: the wind vane's 4.7 kΩ
  pull-up (R17) to 5 V on A0, and its I2C level shifters' pull-ups to 5 V on
  SDA/SCL and A4/A5. Next for this board instead: the VL53L0X (I2C2 0x29,
  XSHUT PC6, GPIO1 PC7/EXTI7, from UM2153) as a snow depth gauge, read
  indoors first.
- Later, maybe: bus transactions as queued objects carrying their callbacks
  (a big design change across itransport), and the SPI transfers on DMA
  rather than the HAL's interrupt functions. Both belong in Claude-iTransport
  and need a design agreed first.

## Working with the owner

- Develop on a `claude/...` branch, commit, push, then ask before opening a
  pull request. When asked, open it against `main` and merge it with a
  regular merge commit.
- Commit messages say what changed and how it was verified. Never put a
  model name in commits, PRs or code.
- Every change gets an entry in `CHANGELOG.md`, in the same commit, under
  `## Unreleased` and today's date (newest first), in Added, Changed, Removed
  or Fixed; link the pull request once it exists.
- Be explicit about what was not verified (hardware, STM32CubeIDE).
- Never commit `wifi_secrets.h` or `aws_secrets.h`, and never log the Wi-Fi
  passphrase (the ISM43362's `C?` answer holds it).
