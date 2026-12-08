# Changelog

## Unreleased

### 2026-12-08

#### Added

- The repository, with the B-L475E-IOT01A's examples moved from
  cgriffis46/Claude-iTransport (where their history is, up to its commit
  4a5a245): `b_l475e_iot01a_bringup` (from `iNetTransport/examples`),
  `b_l475e_iot01a_st_trace` (from `iNetTransport/examples`) and
  `l475_davis_iss` (from `iRadio/examples/stm32`).
- `sync_from_claude_itransport.sh`: Claude-iTransport's iTransport,
  iNetTransport, isensor, iDisplay, iAuth, iRadio and iWeather modules
  (tracked files only, no tests or examples) and the L432 bring-up's
  `services.cpp`/`services.h` copied into `lib/Claude-iTransport`, the commit
  in `SOURCE.txt`; synced from 4a5a245.
- `lib/littlefs`: LittleFS v2.9.3, which the bring-up now takes by default
  (it looked for a clone next to the repository before).

#### Changed

- The examples find the drivers in `lib/Claude-iTransport` (they were inside
  Claude-iTransport's tree). Checked: all three build for the board with xPack
  GCC 14.2.1 against ST's L4 HAL, cmsis_device_l4, CMSIS 5 and FreeRTOS
  10.3.1 (the bring-up with LittleFS from `lib/littlefs`: 213 KB of flash,
  73.2 KB of SRAM1, all of SRAM2; the Davis ISS and the ST trace 35.8 KB of
  flash each), with no new warnings. Not run on the board after the move.
