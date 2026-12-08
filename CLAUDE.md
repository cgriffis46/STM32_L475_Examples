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

## Plans (the owner's, 2026-12-08)

- A weather station example with the SparkFun Weather Shield on the board's
  Arduino header: Wi-Fi only, uploading straight to Weather Underground (Wi-Fi
  range is the limit to keep in mind). The Davis ISS stays in its own
  examples; the radio isn't combined with Wi-Fi (SPI3 is shared and the two
  chips need different word sizes). The shield's parts and pins are to be
  checked against SparkFun's schematic and ST's board manual before wiring:
  nothing about them here is verified yet.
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
