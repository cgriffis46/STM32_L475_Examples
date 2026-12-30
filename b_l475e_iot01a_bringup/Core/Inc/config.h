/*
 * config.h — what the B-L475E-IOT01A bring-up does. Every setting can also
 * be given to CMake (-DWIFI_SSID=..., -DWIFI_SPI_PRESCALER=...).
 */
#ifndef BRINGUP_CONFIG_H
#define BRINGUP_CONFIG_H

/* The network and passphrase: -DWIFI_SSID/-DWIFI_PASS, or Core/Inc/wifi_secrets.h
 * (git-ignored; copy wifi_secrets.h.example). A 2.4 GHz network. */
#if !defined(WIFI_SSID) && defined(__has_include)
#if __has_include("wifi_secrets.h")
#include "wifi_secrets.h"
#endif
#endif
#ifndef WIFI_SSID
#define WIFI_SSID "your-ssid"
#endif
#ifndef WIFI_PASS
#define WIFI_PASS "your-passphrase"
#endif

/* SPI3's clock for the module: 80 MHz / 8 = 10 MHz, ST's (its comment: the
 * module takes up to 20 MHz). Zephyr runs it at 2 MHz: /32 is 2.5 MHz, and
 * slow enough for a 10 MS/s logic analyser to decode. */
#ifndef WIFI_SPI_PRESCALER
#define WIFI_SPI_PRESCALER SPI_BAUDRATEPRESCALER_8
#endif

/* WAKEUP's level while running: 0 as ST's es_wifi_io.c drives it, 1 as
 * Zephyr's devicetree (active high). Which the module wants isn't known here. */
#ifndef WIFI_WAKE_HIGH
#define WIFI_WAKE_HIGH 0
#endif

/* The web HMI (web.cpp; CMake's WEB_HMI, on by default, not in the AWS
 * build): the HMI page on port WEB_PORT, WEB_CLIENTS connections at once. */
#ifndef BRINGUP_WEB
#define BRINGUP_WEB 0
#endif
/* 1: on the board (2026-12-08) the ISM43362 refused a second server on
 * the web's port ("[TCP SVR] Could not create TCP socket") while one
 * already had it, so a second client slot only retried a refused listen. */
#ifndef WEB_CLIENTS
#define WEB_CLIENTS 1
#endif
/* Requests a web connection serves before it is closed. 1: with one client
 * a browser's kept-alive connection (the page asks for its values every
 * few seconds) kept a second device out (the board, 2026-12-08). */
#ifndef WEB_REQUESTS_PER_CONNECTION
#define WEB_REQUESTS_PER_CONNECTION 1
#endif
/* The web HMI's TCP port. Port 80 works on the board (2026-12-08); it once
 * seemed not to, but that was the time client's P5=0 stopping the server. */
#ifndef WEB_PORT
#define WEB_PORT 80
#endif
/* How long the ISM43362 may take to answer a command before it is reset
 * (the driver's default is 2000 ms). 10 s on the board (2026-12-08) showed the
 * module frozen, READY low with no rise, not slow; the slowest real answer
 * seen was C0's 2.9 s, which has its own limit (joinTimeoutMs). */
#ifndef WIFI_CMD_TIMEOUT_MS
#define WIFI_CMD_TIMEOUT_MS 3000
#endif
/* While the web server listens, the driver sends P? only after the module says
 * "Accepted", or this long after the last P? (the driver's default is 2000).
 * On the board (2026-12-14) no "Accepted" ever came before a P?, so every
 * accept waits for this: a page updates every 2 s. 2000: the board ran 21.4 h
 * with it (2026-12-15) and no module hang, past the old every-250-ms poll's
 * longest run (about 20 h; P? is the command the module hung on). 500 would
 * send four times the P?s when idle. 0: the old poll. */
#ifndef WIFI_PEER_BACKSTOP_MS
#define WIFI_PEER_BACKSTOP_MS 2000
#endif
/* Thread stacks, bytes, from the FreeRTOS heap. The "wifi" thread runs the
 * driver and its taps: at 1536 the board (1216c, 2026-12-17, 34 h) left 496
 * never used. The bring-up thread runs LittleFS, the data log and the stats:
 * at 3072 it left 440. Both shown on the stats line. */
#ifndef WIFI_THREAD_STACK
#define WIFI_THREAD_STACK 2048
#endif
#ifndef BRINGUP_THREAD_STACK
#define BRINGUP_THREAD_STACK 4096
#endif
/* The web server's set-up on the module: P8 (backlog, 0..6) and PK (TCP
 * keep-alive in ms, 0: no PK sent). 1215c used Inventek's multi-accept recipe
 * (6 and 3000): the module then announced each connection ("Accepted"), but
 * under load (2026-12-16) its accept loop stopped after "[TCP SVR] Error
 * getting IP address of connected TCP client" and took nothing more until a
 * module reset, P? still saying the server ran; and CR took 1.5 s. 1214d's
 * 1 and no PK recovered after the load. */
#ifndef WIFI_SERVER_BACKLOG
#define WIFI_SERVER_BACKLOG 1
#endif
#ifndef WIFI_SERVER_KEEPALIVE_MS
#define WIFI_SERVER_KEEPALIVE_MS 0
#endif
/* The module's "Accepted" messages in the log with the command they came on
 * (MR, or ahead of another answer): the first this many. 0: none. */
#ifndef WIFI_ACCEPT_LOG_LINES
#define WIFI_ACCEPT_LOG_LINES 40
#endif
/* 1: the module's answers to the socket commands (P0..P8, and P? and MR
 * when they change) in the log, the first 60 of them; for chasing the
 * module's socket behaviour. Off since the web server works on the board. */
/* When the setup access point starts, the module's next socket answers go to
 * the log (the WIFI_SOCKET_TAP lines): how many. 0: none. */
#ifndef AP_SOCKET_TAP_LINES
#define AP_SOCKET_TAP_LINES 20
#endif
#ifndef WIFI_SOCKET_TAP
#define WIFI_SOCKET_TAP 0
#endif

/* The serial terminal (console.cpp; CMake's TERMINAL_SHELL, on with LittleFS
 * and the web HMI): xShell with logins on USART1, the log in a ring of
 * CONSOLE_LOG_LINES lines read with `log`. */
#ifndef BRINGUP_SHELL
#define BRINGUP_SHELL 0
#endif
#ifndef CONSOLE_LOG_LINES
#define CONSOLE_LOG_LINES 32
#endif

/* Echo clients served at once. The module has four sockets: with the web
 * HMI's two, one echo client and one spare. 0 turns the echo service off
 * (on the board, 2026-12-08, port 7 accepted while port 80 never did: to
 * see whether the module serves one TCP server at a time). */
/* The setup access point (wifisetup.cpp), started by holding B1 for
 * AP_HOLD_MS or by the shell's `wifi ap`: "L475-" and the MAC's last three
 * bytes, WPA2 with a password made from the RNG at the first start of each
 * boot and printed in the log, on AP_CHANNEL. A test of the module's access
 * point before the captive portal (the password isn't kept on the flash yet). */
#ifndef AP_HOLD_MS
#define AP_HOLD_MS 5000
#endif
#ifndef AP_CHANNEL
#define AP_CHANNEL 6
#endif
/* 1: start the setup access point with the module's own A0, which runs
 * Inventek's setup page (http://192.168.10.1/, the module's web server) and
 * answers only once a network is picked there (Inventek's manual,
 * DOC-UM-20035-4.3); it may take WIFI_AP_A0_TIMEOUT_MS, then the module is
 * reset. Nothing else reaches the module meanwhile. 0: AD (the module's
 * small web server keeps port 80; ours gets no connections there). A test of
 * the module's page (2026-12-08). */
#ifndef WIFI_AP_A0
#define WIFI_AP_A0 1
#endif
#ifndef WIFI_AP_A0_TIMEOUT_MS
#define WIFI_AP_A0_TIMEOUT_MS 600000
#endif
/* 1: a UDP echo on WIFI_UDP_ECHO_PORT (the ISM43362's responder, on its
 * socket 3: three sockets left), on the access point and a joined network
 * alike. For checking the module's UDP server; the captive portal's DNS
 * takes this place later. */
#ifndef WIFI_UDP_ECHO
#define WIFI_UDP_ECHO 1
#endif
#ifndef WIFI_UDP_ECHO_PORT
#define WIFI_UDP_ECHO_PORT 7
#endif

#ifndef WIFI_ECHO_CLIENTS
#if BRINGUP_WEB
#define WIFI_ECHO_CLIENTS 0
#else
#define WIFI_ECHO_CLIENTS 3
#endif
#endif

/* Modbus TCP (modbus.cpp; CMake's MODBUS_TCP, off by default): the HMI's
 * tags, read only, on MODBUS_PORT, one client at a time. Not with the web
 * server: on the board (2026-12-19) the ISM43362 gave connections to
 * whichever server's P? asked first (Modbus clients got web pages) and once
 * stopped taking connections for minutes. Sockets: the web server's, this
 * one's and the time client's are the three the ISM43362 has left beside
 * the UDP responder's. */
#ifndef BRINGUP_MODBUS
#define BRINGUP_MODBUS 0
#endif
#ifndef MODBUS_PORT
#define MODBUS_PORT 502
#endif
/* A client silent this long is closed, so a SCADA that went away doesn't
 * hold the only slot. */
#ifndef MODBUS_IDLE_MS
#define MODBUS_IDLE_MS 60000
#endif
/* xModbusTcpServer.h's estimate is 1.5 KB; the stats line shows what's left. */
#ifndef MODBUS_THREAD_STACK
#define MODBUS_THREAD_STACK 2048
#endif

/* The AWS build (CMake builds it as b_l475e_iot01a_aws when MBEDTLS_DIR is
 * given): after DNS, AWS IoT Core over MQTT on mutual TLS instead of the echo
 * service. The thing: -DAWS_ENDPOINT/... or Core/Inc/aws_secrets.h
 * (git-ignored; copy aws_secrets.h.example). */
#ifndef BRINGUP_AWS
#define BRINGUP_AWS 0
#endif
#if BRINGUP_AWS
#if !defined(AWS_ENDPOINT) && defined(__has_include)
#if __has_include("aws_secrets.h")
#include "aws_secrets.h"
#endif
#endif
#ifndef AWS_ENDPOINT
#define AWS_ENDPOINT "your-endpoint-ats.iot.us-east-1.amazonaws.com"
#define AWS_NO_THING 1
#endif
#ifndef AWS_THING_NAME
#define AWS_THING_NAME "your-thing"
#endif
#ifndef AWS_DEVICE_CERT
#define AWS_DEVICE_CERT ""
#endif
#ifndef AWS_DEVICE_KEY
#define AWS_DEVICE_KEY ""
#endif
/* How often the status is published, ms. */
#ifndef AWS_PUBLISH_MS
#define AWS_PUBLISH_MS 30000
#endif
/* The MQTT thread's stack, bytes: the TLS handshake (RSA, ECC) runs on it. */
#ifndef AWS_MQTT_STACK
#define AWS_MQTT_STACK 6144
#endif
#endif

/* The time of day (clock.cpp): the RTC on the LSE, set from the Date header
 * of an HTTP answer from TIME_URL (plain HTTP; any server with a clock sends
 * one: RFC 9110). Google's generate_204 answers with no body. A date before
 * TIME_MIN_UTC (2026-01-01) is refused as wrong. Again every TIME_SYNC_MS,
 * every TIME_RETRY_MS until the first. Not in the AWS build. */
#ifndef TIME_URL
#define TIME_URL "http://www.google.com/generate_204"
#endif
#ifndef TIME_MIN_UTC
#define TIME_MIN_UTC 1767225600u
#endif
#ifndef TIME_SYNC_MS
#define TIME_SYNC_MS (6u * 3600u * 1000u)
#endif
#ifndef TIME_RETRY_MS
#define TIME_RETRY_MS 60000u
#endif

/* The board's HTS221 and LPS22HB on I2C2 (sensors.cpp): their drivers run
 * every SENSOR_POLL_MS; a reading older than SENSOR_STALE_MS counts as none. */
#ifndef SENSOR_POLL_MS
#define SENSOR_POLL_MS 10u
#endif
#ifndef SENSOR_STALE_MS
#define SENSOR_STALE_MS 5000u
#endif
/* The board's VL53L0X (time of flight, sensors.cpp): a measurement every
 * TOF_PERIOD_MS taking TOF_BUDGET_US (longer: less noise), and the median
 * of the last TOF_WINDOW of them (compile time; a minute here), none while
 * fewer than a third found a target. */
#ifndef TOF_PERIOD_MS
#define TOF_PERIOD_MS 1000u
#endif
#ifndef TOF_BUDGET_US
#define TOF_BUDGET_US 200000u
#endif
#ifndef TOF_WINDOW
#define TOF_WINDOW 60
#endif

/* The data log (datalog.cpp, with LittleFS: CMake's BRINGUP_LOG, on with
 * LITTLEFS_DIR): a record every LOG_PERIOD_MS into a CSV file a day under
 * /www/log on the QSPI flash, LOG_FLUSH_RECORDS records an append (or the
 * oldest LOG_FLUSH_MS old). Days are UTC + LOG_DAY_OFFSET_S. Files go,
 * oldest first, when less than LOG_MIN_FREE_KB is free. */
#ifndef BRINGUP_LOG
#define BRINGUP_LOG 0
#endif
#ifndef LOG_PERIOD_MS
#define LOG_PERIOD_MS 60000u
#endif
#ifndef LOG_FLUSH_RECORDS
#define LOG_FLUSH_RECORDS 10u
#endif
#ifndef LOG_FLUSH_MS
#define LOG_FLUSH_MS 600000u
#endif
#ifndef LOG_DAY_OFFSET_S
#define LOG_DAY_OFFSET_S 0
#endif
#ifndef LOG_MIN_FREE_KB
#define LOG_MIN_FREE_KB 512u
#endif

/* How often the statistics lines are logged, ms. With the console a minute:
 * its log keeps CONSOLE_LOG_LINES lines, and ten lines every 10 s pushed
 * everything else out of `log` within half a minute (seen on the board). */
#ifndef STATS_PERIOD_MS
#if BRINGUP_SHELL
#define STATS_PERIOD_MS 60000
#else
#define STATS_PERIOD_MS 10000
#endif
#endif

#endif /* BRINGUP_CONFIG_H */
