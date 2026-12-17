# STM32_L475_Examples

Firmware for ST's B-L475E-IOT01A Discovery kit (STM32L475VG, Cortex-M4F,
80 MHz), built on the non-blocking drivers of
[cgriffis46/Claude-iTransport](https://github.com/cgriffis46/Claude-iTransport).

| Example | What it is |
| --- | --- |
| [`b_l475e_iot01a_bringup`](b_l475e_iot01a_bringup/README.md) | FreeRTOS: the ISM43362 Wi-Fi, the QSPI flash with LittleFS, the HTS221 and LPS22HB, a daily CSV data log, a web HMI with live values, logins and Wi-Fi set-up at a serial console, the RTC set from an HTTP Date header; optionally AWS IoT Core over mutual TLS. Also an STM32CubeIDE project. |
| [`b_l475e_iot01a_st_trace`](b_l475e_iot01a_st_trace/README.md) | ST's own WiFi_HTTP_Server from the STM32CubeL4 package, unchanged, with every command to the Wi-Fi module and every answer traced on the serial port: a reference to compare the driver with. |
| [`ism43362_backup`](ism43362_backup/README.md) | Bare metal: a passthrough from the ST-LINK's COM port to the Wi-Fi module's ROM bootloader, to read the module's firmware for a backup (read only). |
| [`l475_davis_iss`](l475_davis_iss/README.md) | Bare metal: the board's SPIRIT1 as a Davis Vantage Pro2 ISS transmitter, heard by a Davis console, with the HTS221's temperature and humidity. |

## What you need

- An `arm-none-eabi-gcc` (xPack GCC 14 is what these were built with) and
  CMake 3.20 or later; or STM32CubeIDE, which brings both (the bring-up is a
  CubeIDE CMake project).
- The STM32Cube MCU package for the L4 (CubeMX or CubeIDE install it in
  `~/STM32Cube/Repository`; each example finds the newest, or give
  `-DSTM32CUBE_L4_DIR=<path>/STM32Cube_FW_L4_V1.x.y`). ST's files are not
  copied here.
- Python 3 for the bring-up's web HMI (its page is generated at build time).
- On Windows, give CMake `-G "Unix Makefiles"` or Ninja.

Each example's README has its build, flashing (drag the `.bin` onto the
ST-LINK drive) and what its serial log says.

## Layout

```
b_l475e_iot01a_bringup/   the FreeRTOS bring-up
b_l475e_iot01a_st_trace/  ST's WiFi_HTTP_Server, traced
ism43362_backup/          the Wi-Fi module's bootloader passthrough (backup)
l475_davis_iss/           the simulated Davis ISS
lib/Claude-iTransport/    Claude-iTransport's modules, copied (see below)
lib/littlefs/             LittleFS v2.9.3 (BSD-3-Clause), copied unchanged
```

## The drivers: lib/Claude-iTransport

The drivers are written and tested in Claude-iTransport (host tests,
simulated chips, vendors' own code run against the same simulations). This
repository carries a copy of the modules the examples use, in Claude-iTransport's
own folder layout, made by:

```bash
sh sync_from_claude_itransport.sh /path/to/Claude-iTransport
```

It copies only files git tracks there (no tests, examples or build output),
plus the L432 bring-up's test services the L475 bring-up serves its echo port
with, and writes the commit to `lib/Claude-iTransport/SOURCE.txt`. Fix a
driver in Claude-iTransport, then sync; don't edit the copy.

The bring-up's web code has a host test in Claude-iTransport
(`BringupWeb_test`), which builds it from a checkout of this repository next
to Claude-iTransport's.

## Secrets

The Wi-Fi network and AWS keys go in git-ignored headers
(`Core/Inc/wifi_secrets.h`, `aws_secrets.h`, each with an `.example`), or, in
the bring-up with LittleFS, are typed at the serial console and kept on the
flash (the passphrase in the clear: the module needs it). A built `.bin`
holds whatever network was compiled in: don't share one.

## Licence

MIT (`LICENSE`). LittleFS is BSD-3-Clause (`lib/littlefs/LICENSE.md`). ST's
files, which the builds take from the STM32Cube package, are under ST's own
licences.
