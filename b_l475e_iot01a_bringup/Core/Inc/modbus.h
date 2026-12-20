/*
 * modbus.h — the bring-up's Modbus TCP server (modbus.cpp): the web HMI's
 * tags, read only, on port MODBUS_PORT (502).
 *
 * The owner's choice (2026-12-15): our own server on the L475, not on the
 * Wi-Fi module; reads only, because Modbus TCP has no authentication. Writes
 * (functions 05, 06, 15, 16) are answered with exception 01. Nothing that
 * drives an output is mapped, and nothing ever should be.
 */
#ifndef BRINGUP_MODBUS_H
#define BRINGUP_MODBUS_H

#include <stdint.h>
#include "iTagSource.h"
#include "xModbusTcpServer.h"
#include "xNetInterface.h"

/* Checks the register map and starts the server's thread: one connection at
 * a time (one of the ISM43362's three sockets). false (logged) if the map is
 * wrong or the thread can't be made. tags must outlive the server. */
bool modbus_start(xNetInterface &net, idisplay::iTagSource &tags);

/* The server's counts (all 0 before modbus_start()). */
xModbusTcpServer::Stats modbus_stats();

/* Bytes of the server thread's stack never used (0 before modbus_start()). */
uint32_t modbus_stack_free();

#endif
