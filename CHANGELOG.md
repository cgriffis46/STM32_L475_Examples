# Changelog

## Unreleased

### 2026-12-30

#### Added

- `-DTOF_REMOTE=ON`: the bring-up reads a VL53L0X on a cable (I2C1 on the
  Arduino header: D15 SCL, D14 SDA, XSHUT on D2) in place of the board's,
  for the snow gauge's arm, on a mutex of its own. Off by default. Image
  1230b has it on. Checked: both builds (76.9 KB of RAM with it), I2C1's
  interrupts linked to their handlers, BringupWeb_test on the PC. Not run on
  a board.
- The bring-up reads the board's VL53L0X (time of flight), the first step of
  a snow gauge: once a second with a 200 ms budget, in the sensor thread
  (its stack 1.5 KB, was 1 KB; what's left is on the stats line). A new HMI
  screen, seven `tof.` tags, two stats lines and four CSV columns at the end
  of each record (a day's file begun by an older image keeps its old
  header). XSHUT (PC6) holds the sensor in reset until I2C2 is up. Synced
  Claude-iTransport 9a5f480 (`iWeather/snow`). Image 1230a. Checked: the
  three examples build (the bring-up 242 KB of flash); BringupWeb_test,
  vl53l0x_test and range_window_test pass on the PC. `sensors.cpp` itself
  has no host test, and neither it nor the vl53l0x driver has run on a board.
- Board results for the 1219d image (web server only, backlog 1) ([#6](https://github.com/cgriffis46/STM32_L475_Examples/pull/6)), from the
  owner's console logs. No firmware change. Two more runs since the 72,377 s
  one, both without a module reset, a lost link, a web error or a dropped
  log record:
  - From 2026-12-22 to at least 205,611 s (57 h): 844 web requests, 6 of
    5,084,004 module commands answered with an error.
  - From 2026-12-25 to at least 433,733 s (5.0 days, still running): 14,026
    web requests, 14 of 10,772,485 module commands answered with an error,
    7,220 log records written, 21 time syncs. Lowest free heap 38,608 B and
    1,168 of the `wifi` thread's 2,048 B of stack never used, the same in
    every run.
  - The board restarted between runs. Before the 22 December run the PC
    powering it had restarted; the owner suspects the same on 25 December.
  - The uptime counter runs about 0.05 % slow against the RTC (46 s in a
    day). The MSI locked to the LSE at about 3.998 MHz would explain it
    (general knowledge, not checked against ST's manual). Dates and times
    come from the RTC and aren't affected.

### 2026-12-20

#### Changed

- `lib/Claude-iTransport` synced to Claude-iTransport 10821f7 ([#5](https://github.com/cgriffis46/STM32_L475_Examples/pull/5); its main
  after cgriffis46/Claude-iTransport#112). New in the copy: `iaqcore`,
  `vl53l7cx`, `I2cBlockTransport`/`Stm32HalI2cBlockTransport`, vl53l8cx as
  the shared `vl53lmz` engine, and `tools/modbus_poll.py`. A stray
  `__pycache__` file that came with the last sync is gone. None of these
  are used by the examples. Checked: all three build; the bring-up's image
  is byte for byte the 1219d image that ran 20 h on the board (0 module
  resets, 0 web errors); the ST trace and simulated ISS examples compile
  no changed file.

### 2026-12-19

#### Changed

- Modbus TCP is off by default (`MODBUS_TCP` OFF) ([#4](https://github.com/cgriffis46/STM32_L475_Examples/pull/4)): one TCP server at a time
  on the ISM43362's firmware. On the board (1219a to 1219c) with the web
  server on 80 and Modbus on 502, the module gave new connections to
  whichever server's P? asked first: Modbus clients got web pages, the
  Modbus server read browsers' requests (0 good requests in 7 connections),
  and in the 1219c trace one browser connection (client port 59332) was
  shown on both sockets, served and let go by each, after which the module
  took no TCP connection for minutes (ping answered; it came back by
  itself). Synced Claude-iTransport c0914a9: the driver now resets the
  module when a P? shows a connection another socket holds or let go of in
  the last 10 s (`doubleClaimMs`), counted as "double" on the stats line.
  `wifi trace` remembers each socket's last P? answer, so two servers'
  unchanged answers aren't all logged. `-DWIFI_SERVER_BACKLOG=n` sets the
  web server's P8 backlog (default 1). Images 1219d (backlog 1) and
  1219d_bl3 (backlog 3). Checked: builds, the other two examples build; the
  guard is tested in Claude-iTransport. On the board: 1219d (web only) ran
  72,377 s with 0 module resets, 0 double claims and 1,280 web connections
  without an error; with Modbus too (1219d_mb_bl3) the guard reset the
  module 4 times, once per crossing, each back within about 4 to 24 s.

#### Added

- During `wifi trace` ([#4](https://github.com/cgriffis46/STM32_L475_Examples/pull/4)) the P0 commands aren't logged; each data line names
  the socket the last P0 selected instead. On the board (1219b) P0=1 and
  P0=3 alternated every 50 ms, a 1 KB piece of the trace filled every 1.6 s,
  and the lines that came while a piece waited for the flash were lost (297
  dropped), among them the moment a Modbus connection was closed after the
  HMI page loaded. Image 1219c. Checked: builds. Not run on the board.

- `wifi trace` ([#4](https://github.com/cgriffis46/STM32_L475_Examples/pull/4)) also logs each send (S3) and each read that brought data
  (R0): its length and first 16 bytes, after the P0 that chose the socket.
  On the board (1219a) with the HMI page open and a Modbus client reading
  once a second, the Modbus client got the web server's HTTP answers
  (pymodbus: "Invalid Modbus protocol id" 21584, "TP") and the Modbus
  server counted 2 bad frames: the trace is to show where the connections
  cross. Image 1219b. Checked: builds. Not run on the board.

- Modbus TCP in the bring-up ([#4](https://github.com/cgriffis46/STM32_L475_Examples/pull/4)) (`modbus.cpp`, CMake's `MODBUS_TCP`, on with the
  web HMI): the HMI's tags, read only, on port 502 (`MODBUS_PORT`), one
  client at a time, through Claude-iTransport's `ModbusTagMap` and
  `xModbusTcpServer`. Floats and x10 integers for the HTS221 and LPS22HB,
  RSSI, uptime, heap, UTC, log and web counts in input registers (04) and
  the same in holding registers (03); link, sensor, time, log and flash
  flags as discrete inputs (02). Writes answer exception 01; nothing that
  drives an output is mapped. A `[stats] modbus` line and its thread's
  stack. Image 1219a. Checked: builds (+4.4 KB flash, +344 B SRAM1, no new
  warnings); the map, cut from modbus.cpp, run on the PC through
  ModbusTagMap over bringup.cpp's tag names (every tag found, `check()` Ok,
  values and scaling, the gap between blocks exception 02, no reading NaN
  or exception 04). Not run on the board: whether the ISM43362 keeps a
  second TCP server (502 beside 80) is not known.

### 2026-12-18

#### Changed

- ([#3](https://github.com/cgriffis46/STM32_L475_Examples/pull/3)) The Wi-Fi chip's stats are four short lines instead of two long ones: the
  console's `log` keeps 100 characters a line, so `joins kept`/`by a reset`
  and the relisten, cleanup, READY and abort counts were cut off (seen on
  the board, 1217a). Image 1218a. Checked: builds. Not run on the board.

### 2026-12-17

#### Fixed

- ([#3](https://github.com/cgriffis46/STM32_L475_Examples/pull/3)) Synced Claude-iTransport fb1b570 ([Claude-iTransport#109](https://github.com/cgriffis46/Claude-iTransport/pull/109)): a `wifi join` of the network the module
  is already on sends nothing and answers at once; another network is joined
  after a module reset instead of CD. On the board (1216c, 2026-12-17) a
  `wifi join` of the joined network went CD and C0, and the web server's
  starts were then refused "Already Connected" until the refusal window
  reset the module. The stats line counts both (`joins kept`, `joins by a
  reset`). Checked: builds (232.6 KB, 75.7 KB of SRAM1). Not run on the
  board.

#### Changed

- ([#3](https://github.com/cgriffis46/STM32_L475_Examples/pull/3)) The "wifi" thread's stack is 2 KB and the bring-up thread's 4 KB
  (`WIFI_THREAD_STACK`, `BRINGUP_THREAD_STACK` in config.h; were 1.5 and 3
  KB). In the board's 34 h run of 1216c they left 496 and 440 bytes never
  used. Both come from the FreeRTOS heap, whose lowest point was 40.2 KB:
  1.5 KB less of it now. Checked: builds. Not run on the board.

#### Added

- `ism43362_backup`: bare metal (registers only, 2.2 KB), the board as a
  passthrough from the ST-LINK's COM port (USART1) to the Wi-Fi module's UART
  (USART3, PD8/PD9), with the module reset into its ROM bootloader (BOOT0 on
  PB12, reset on PE8; pins from UM2153 and ST's schematic), so stm32flash or
  STM32CubeProgrammer can read the module's firmware for a backup. 115200 8E1
  both sides (`HOST_8N1` for the PC's side), the bytes of the reset and its
  settling dropped, LED2 for the state, B1 between bootloader and firmware.
  Read only; the README lists the tool options never to use (removing read
  protection erases the module). Checked: `relay_test` (1799 checks, ASan and
  UBSan: the rings through every byte value and the 32-bit wrap, the reset
  sequence's timing and BOOT0 at release), both builds with no warnings, the
  vector table's USART1/USART3/SysTick entries. Not run on the board; the
  bootloader's framing, ports and addresses are general knowledge of ST's
  AN2606, not read here. ([#2](https://github.com/cgriffis46/STM32_L475_Examples/pull/2))

### 2026-12-16

#### Changed

- The web server's set-up on the ISM43362 is back to 1214d's: P8=1 and no
  PK (`WIFI_SERVER_BACKLOG`, `WIFI_SERVER_KEEPALIVE_MS` in config.h; 1215c
  sent Inventek's P8=6 and PK=1,3000). With those the module announced every
  connection, but under load (2026-12-16, 4 web_load clients, a phone and a
  browser) its server stopped taking connections after "[TCP SVR] Error
  getting IP address of connected TCP client" and stayed so until a module
  reset (P? still said the server ran; a rejoin, which sets it up the same
  way, didn't help); 1214d's set-up recovered once the load stopped. Checked:
  builds (232.1 KB text, 75.7 KB of SRAM1). Not run on the board. ([#2](https://github.com/cgriffis46/STM32_L475_Examples/pull/2))

#### Fixed

- Synced Claude-iTransport 396dd94: an "Accepted" message naming the
  client's port (as the board's module now gives it, "Accepted
  192.168.1.216:61127") sends the P? at once; before, none of 76
  announcements did and every accept waited for the 2 s fallback. Checked:
  builds (232.1 KB text, 75.7 KB of SRAM1). Not run on the board. ([#2](https://github.com/cgriffis46/STM32_L475_Examples/pull/2))
- The bring-up's "wifi" thread overflowed its 1 KB stack on the board
  (`*** PANIC: stack overflow in task 'wifi'`, the 1215c image): the trace
  added on 2026-12-15 gave the answer tap's `tapText()` 408 bytes of frame
  (two 140 byte buffers) and `traceKeep()` 192, on top of the driver's
  `finish()` (248) and newlib's snprintf, and every ERROR answer goes through
  `tapText()` with or without a trace. Their buffers are static now (the
  "wifi" thread is their only caller): 56 and 32 bytes by `-fstack-usage`.
  The thread gets 1.5 KB (from the FreeRTOS heap), and the stats line shows
  how much of it was never used. Checked: builds (232.0 KB text, 75.7 KB of
  SRAM1), frame sizes by `-fstack-usage`. Not run on the board. ([#2](https://github.com/cgriffis46/STM32_L475_Examples/pull/2))

### 2026-12-15

#### Added

- `wifi trace [n]` at the console (admin): the next n answers to the
  ISM43362's socket commands (P0..P8; P? and MR when they change; 200 by
  default, 0 stops it) in the log, and with the data log also in the reset
  log's file (`/log/wifiNNNN.txt`, reports headed "trace, up N s:", up to
  1 KB each, ended when full, after 10 s or when the trace ends; a reset's
  report replaces a trace's not yet ended). The stats line shows the trace's
  progress and the starts refused "Already Connected". ([#2](https://github.com/cgriffis46/STM32_L475_Examples/pull/2))

#### Fixed

- Synced Claude-iTransport a283772: the ISM43362's servers are set up as
  Inventek's multi-accept recipe, P8=6 (was 1) and PK=1,3000 (keep-alive)
  before P5=11. Checked: builds for the board (231.9 KB text, 75.1 KB of
  SRAM1). Not run on the board. ([#2](https://github.com/cgriffis46/STM32_L475_Examples/pull/2))
- Synced Claude-iTransport 1ba83a7: after a server start refused "Already
  Connected" the ISM43362 driver sends P0 again before the next command (in
  Inventek's firmware every P5/P6 acts on the socket P0 last selected, and
  that answer means the selected socket is in use). Checked: builds for the
  board (same sizes as below). Not run on the board. ([#2](https://github.com/cgriffis46/STM32_L475_Examples/pull/2))
- Synced Claude-iTransport 7ba1a64: the ISM43362 driver now resets the module
  when 6 server starts are refused "Already Connected" within 30 s, whatever
  started between them (the board, under four web clients, went minutes of
  such refusals with no reset). Checked: builds for the board (226 KB of
  flash, 75.1 KB of SRAM1, SRAM2 full; no new warnings), BringupWeb_test
  passes. Not run on the board. ([#2](https://github.com/cgriffis46/STM32_L475_Examples/pull/2))

#### Changed

- The P? fallback is back at 2 s (`WIFI_PEER_BACKSTOP_MS` 2000, config.h;
  it was 500 ms since 2026-12-14). The board ran 21.4 h on the 2 s fallback
  (38,350 P?s) with no module hang, longer than the 250 ms poll's longest run
  (about 20 h). Since the module never says "Accepted" before a P?, 500 ms
  would send about four times the P?s when idle, the command it hung on. The
  "Accepted" log lines stay, to find where the module puts them. Checked:
  builds for the board. Not run on the board. ([#2](https://github.com/cgriffis46/STM32_L475_Examples/pull/2))

### 2026-12-14

#### Changed

- Web page updates on the bring-up took up to 2 s (4 s with two browsers):
  the module never said "Accepted" before a P? (stats "0 after an Accepted"),
  so every connection waited for the driver's 2 s fallback P?. The fallback is
  500 ms now (`WIFI_PEER_BACKSTOP_MS`, config.h; about half the P?s of the old
  250 ms poll). The first 40 "Accepted" messages go to the log with the
  command they came on (`[wifi] in MR: ...` or `[wifi] ahead of P?: ...`;
  `WIFI_ACCEPT_LOG_LINES`), and the stats line counts them ("Accepted in MR N,
  ahead M"), to find where this module puts them. Only MR's answer and
  messages ahead of other answers are looked at, never C?'s. Synced from
  Claude-iTransport 36a90a0. Checked: builds for the board with no new
  warnings (230.8 KB flash, SRAM1 75.1 KB). Not run on the board. ([#2](https://github.com/cgriffis46/STM32_L475_Examples/pull/2))

#### Fixed

- The ISM43362 hung now and then on a P? (the web server's "anyone
  connected?" poll), every 250 ms while the server listened: every hang in
  the board's reset logs outside the access point (16, 2026-12-08 to 12-14)
  was a P? left unanswered, never an MR or an R0. The driver now reads MR
  every 250 ms and sends P? only after the module says "[TCP SVR] Accepted",
  or 2 s after the last one: about a sixth as many. The stats show the new
  counts ("[stats] wifi: P? sent N, M after an Accepted"). Synced from
  Claude-iTransport 427bcc9 (which also brings itransport's Linux RTOS layer,
  not built here). Checked: builds for the board with no new warnings. Not run
  on the board. ([#2](https://github.com/cgriffis46/STM32_L475_Examples/pull/2))

- The web server stayed down after the Wi-Fi module refused every server
  start with "[TCP  RC] Already Connected" (seen on the board 2026-12-14 after
  a rejoin without a reset, up 27.7 h). The ISM43362 driver now resets the
  module after two such refusals in a row; the stats line counts those resets
  ("resets (N for refused servers)") and the reset log records them. Synced
  from Claude-iTransport 1a9b860, which also brings iDisplay's `prog`
  commands: `xShellProg.cpp` is compiled now (`xShellAuth.cpp` names it).
  Checked: builds for the board with no new warnings. Not run on the board. ([#2](https://github.com/cgriffis46/STM32_L475_Examples/pull/2))

### 2026-12-09

#### Fixed

- When A0 ends without a network (a wrong passphrase picked on the module's
  page answers ERROR after about 100 s, seen on the board 2026-12-09), the log
  says so and that the page starts again, instead of "no answer in 605 s".
  Synced from Claude-iTransport 7f56bdf. Checked: builds for the board with no new
  warnings. Not run on the board ([#1](https://github.com/cgriffis46/STM32_L475_Examples/pull/1)).

- A network picked on the module's setup page is stored now: the Wi-Fi
  thread never waited for the store flag (`kStore`), so `storePage()` never
  ran and `/etc/wifi` stayed empty (the owner's run, 2026-12-08: joined
  "claude" from the page, no "stored" line, nothing to join after a reset).
  Synced from Claude-iTransport 3be7a17. Checked: builds for the board with
  no new warnings (226 KB flash, 75.1 KB SRAM1). On the board (2026-12-09):
  "network "claude" from the module's setup page stored", and after a reset
  `stored network: "claude"` and rejoined ([#1](https://github.com/cgriffis46/STM32_L475_Examples/pull/1)).

### 2026-12-08

#### Added

- A network picked on the module's own setup page (the setup access point,
  `A0`, http://192.168.10.1/) is stored to `/etc/wifi`, so a restart joins it
  again, and the board is a station on it at once (link checks and rejoins as
  after any join; before, the firmware thought the access point was still up).
  The log says "the module's setup page joined a network" and "network ...
  stored"; the passphrase is never logged. Synced from Claude-iTransport
  c151758 (`Param::provisioned`). Checked: builds for the board with no new
  warnings (226 KB flash, 75.1 KB SRAM1). Not run on the board ([#1](https://github.com/cgriffis46/STM32_L475_Examples/pull/1)).

#### Changed

- The setup access point is started with the module's own `A0` for now
  (`WIFI_AP_A0`, 1; 0 puts back `AD`): on the board our page on port 80 got
  no connections, because the module's own small web server answers there (a
  404), and Inventek's AT command manual (DOC-UM-20035-4.3) says `A0` runs
  the module's setup page and answers only once a network is picked there.
  It now waits `WIFI_AP_A0_TIMEOUT_MS` (10 min) instead of 20 s, and the
  log tells you to open http://192.168.10.1/. The answer is logged: its
  "[...]" lines as they are, any other line only by its length. Synced from
  Claude-iTransport ac2b002 (`apStartTimeoutMs`). Checked: builds for the
  board with no new warnings (225 KB flash, 75.1 KB SRAM1). Not run on the
  board; what the module does after its page joins a network (the driver
  doesn't read A0's "[DHCP ]" address yet) is to be seen ([#1](https://github.com/cgriffis46/STM32_L475_Examples/pull/1)).

#### Fixed

- After the module's setup page joined a network, the bring-up still said
  "access point up" (the log line and the stats): `xWifi::accessPoint()` kept
  its own flag. It follows the module at each link-up now (synced from
  Claude-iTransport 915d790), so the page's join logs "the module's setup
  page joined a network" as meant. Checked: builds for the board with no new
  warnings. Not run on the board ([#1](https://github.com/cgriffis46/STM32_L475_Examples/pull/1)).

- The setup access point now serves: on the board it came up at
  192.168.10.1 (`AD`) but every listen on it was refused ("[TCP  RC] Already
  Connected"), the module still holding the home network's web server and
  UDP echo after `CD`. Synced from Claude-iTransport a0b6607, which resets
  the module before starting the access point once it has been used.
  Checked: the bring-up builds for the board with no new warnings (224 KB
  flash, 75.0 KB SRAM1). Not run on the board ([#1](https://github.com/cgriffis46/STM32_L475_Examples/pull/1)).

- The setup access point no longer resets the Wi-Fi module every 20 s: on
  the board ST's `A0` started the access point (a laptop joined) but was
  never answered, so the driver reset the module and tried again (8 resets
  in 5 minutes). Synced from Claude-iTransport 00f2422, which starts it with
  Zephyr's `Z6=192.168.10.1` and `AD` instead. The access point's address
  should now be 192.168.10.1. Checked: the bring-up builds for the board
  with no new warnings (224 KB flash, 75.0 KB SRAM1). Not run on the board ([#1](https://github.com/cgriffis46/STM32_L475_Examples/pull/1)).

#### Added

- The setup access point's first 20 socket answers are logged (P0..P8, and
  P? and MR when they change; `AP_SOCKET_TAP_LINES`, 0 to turn off), armed
  each time `wifi ap` or the B1 hold starts it, so `log 32` shows whether the
  module sees a phone's connection to 192.168.10.1 and what its `[AP DHCP]`
  messages say. `WIFI_SOCKET_TAP` still logs the first 60 from boot. Checked:
  the bring-up builds for the board with no new warnings (75.1 KB SRAM1).
  Not run on the board ([#1](https://github.com/cgriffis46/STM32_L475_Examples/pull/1)).

- The bring-up's setup access point and UDP echo (a test of the ISM43362's
  access point and UDP server before the captive portal): B1 (PC13, EXTI15_10
  on both edges) held 5 s, or the shell's `wifi ap`, starts a WPA2 access
  point "L475-xxxxxx" on channel 6 with a 12-character password from the RNG
  (`provision::makePassword()`, made once a boot, RAM only, shown by `wifi ap`
  and in the log); a UDP echo on port 7 (`WIFI_UDP_ECHO`), the first 20
  datagrams logged with their sender; a stats line for the access point and
  UDP. `board_random()`, and `board_rng_init()` started once. Synced from
  Claude-iTransport d059f44 (`xWifi::startAccessPoint()`, `wifi ap`, the
  ISM43362's access point and responder). Checked: the bring-up builds for
  the board with no new warnings (219 KB flash, 73.2 KB SRAM1, SRAM2 full as
  before), the ST trace and `l475_davis_iss` too. Not run on the board ([#1](https://github.com/cgriffis46/STM32_L475_Examples/pull/1)).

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
