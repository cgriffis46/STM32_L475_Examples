/*
 * modbus.cpp — Modbus TCP on port MODBUS_PORT: the web HMI's tags
 * (bringup.cpp's xTagTable, 32-bit copies refreshed every half second, so
 * a read needs no lock) through iNetTransport's ModbusTagMap, served by
 * xModbusTcpServer. Reads only (01, 02, 03, 04); anything else is
 * exception 01.
 *
 * The map. Unit id: any (echoed). Registers in input registers (04) and,
 * the same, in holding registers (03), since many clients read 03 only.
 * 32-bit values high word first (Modicon's order).
 *
 *   register  type     tag              unit
 *    0- 1     float32  env.t_c          C (HTS221)
 *    2- 3     float32  env.rh_pct       %RH
 *    4- 5     float32  env.p_hpa        hPa (LPS22HB)
 *    6- 7     float32  env.lps_t_c      C (LPS22HB)
 *   10        int16    env.t_c    x10   0.1 C
 *   11        uint16   env.rh_pct x10   0.1 %RH
 *   12        uint16   env.p_hpa  x10   0.1 hPa
 *   13        int16    env.lps_t_c x10  0.1 C
 *   14        int16    wifi.rssi        dBm
 *   20-21     uint32   sys.days         days up
 *   22-23     uint32   sys.time         s into the day up
 *   24-25     uint32   sys.heap         B free
 *   26-27     uint32   sys.heap_min     B, lowest free
 *   28-29     uint32   time.utc_days    days since 1970 (0 until set)
 *   30-31     uint32   time.utc         s into the UTC day
 *   32-33     uint32   log.records      written
 *   34-35     uint32   web.requests     answered
 *   36-37     uint32   wifi.lost        links lost
 *
 *   discrete input (02): 0 wifi.link, 1 env.hts_ok, 2 env.lps_ok,
 *   3 time.known, 4 log.on, 5 flash.ok
 *
 * No reading: the float32 registers hold NaN, and a read of a scaled int16
 * register of that sensor is exception 04 (ModbusTagMap never clamps or
 * makes up a value); env.hts_ok/env.lps_ok say which. Addresses between the
 * blocks are exception 02.
 */

#include "modbus.h"

#include "cmsis_os2.h"
#include "config.h"
#include "log.h"
#include "ModbusTagMap.h"

namespace {

using mbtcp::Table;
using mbtcp::TagEntry;
using mbtcp::TagType;

#define MB_REGS(T)                                                         \
	{T, 0, TagType::Float32, "env.t_c", 1},                                \
	{T, 2, TagType::Float32, "env.rh_pct", 1},                             \
	{T, 4, TagType::Float32, "env.p_hpa", 1},                              \
	{T, 6, TagType::Float32, "env.lps_t_c", 1},                            \
	{T, 10, TagType::Int16, "env.t_c", 10},                                \
	{T, 11, TagType::UInt16, "env.rh_pct", 10},                            \
	{T, 12, TagType::UInt16, "env.p_hpa", 10},                             \
	{T, 13, TagType::Int16, "env.lps_t_c", 10},                            \
	{T, 14, TagType::Int16, "wifi.rssi", 1},                               \
	{T, 20, TagType::UInt32, "sys.days", 1},                               \
	{T, 22, TagType::UInt32, "sys.time", 1},                               \
	{T, 24, TagType::UInt32, "sys.heap", 1},                               \
	{T, 26, TagType::UInt32, "sys.heap_min", 1},                           \
	{T, 28, TagType::UInt32, "time.utc_days", 1},                          \
	{T, 30, TagType::UInt32, "time.utc", 1},                               \
	{T, 32, TagType::UInt32, "log.records", 1},                            \
	{T, 34, TagType::UInt32, "web.requests", 1},                           \
	{T, 36, TagType::UInt32, "wifi.lost", 1}

const TagEntry kMap[] = {
	MB_REGS(Table::InputRegisters),
	MB_REGS(Table::HoldingRegisters),
	{Table::DiscreteInputs, 0, TagType::Bool, "wifi.link", 1},
	{Table::DiscreteInputs, 1, TagType::Bool, "env.hts_ok", 1},
	{Table::DiscreteInputs, 2, TagType::Bool, "env.lps_ok", 1},
	{Table::DiscreteInputs, 3, TagType::Bool, "time.known", 1},
	{Table::DiscreteInputs, 4, TagType::Bool, "log.on", 1},
	{Table::DiscreteInputs, 5, TagType::Bool, "flash.ok", 1},
};
#undef MB_REGS
constexpr uint16_t kMapCount = sizeof kMap / sizeof kMap[0];
static_assert(kMapCount <= mbtcp::ModbusTagMap::kMaxEntries, "the Modbus map is too long");

xModbusTcpServer *g_server = nullptr;
osThreadId_t g_thread = nullptr;

void serverThread(void *arg) {
	static_cast<xModbusTcpServer *>(arg)->run();
	osThreadExit();
}

} // namespace

bool modbus_start(xNetInterface &net, idisplay::iTagSource &tags) {
	static mbtcp::ModbusTagMap map(tags, kMap, kMapCount);
	uint16_t bad = 0;
	const mbtcp::ModbusTagMap::Check c = map.check(&bad);
	if (c != mbtcp::ModbusTagMap::Check::Ok) {
		log_printf("[modbus] the register map is wrong at entry %u (check %u): not started", static_cast<unsigned>(bad),
		           static_cast<unsigned>(c));
		return false;
	}
	// Every tag of the map must be one of the table's: a typo would answer
	// exception 04 for ever.
	for (uint16_t i = 0; i < kMapCount; ++i) {
		if (tags.find(kMap[i].tag) < 0) {
			log_printf("[modbus] no tag \"%s\" (entry %u): not started", kMap[i].tag, static_cast<unsigned>(i));
			return false;
		}
	}
	xModbusTcpServer::Config cfg;
	cfg.port = MODBUS_PORT;
	cfg.idleTimeoutMs = MODBUS_IDLE_MS;
	static xModbusTcpServer server(net, map, cfg);
	osThreadAttr_t a = {};
	a.name = "modbus";
	a.stack_size = MODBUS_THREAD_STACK;
	a.priority = osPriorityBelowNormal;
	g_thread = osThreadNew(serverThread, &server, &a);
	if (g_thread == nullptr) {
		log_printf("[modbus] no thread: FreeRTOS heap");
		return false;
	}
	g_server = &server;
	return true;
}

xModbusTcpServer::Stats modbus_stats() {
	if (g_server == nullptr) return xModbusTcpServer::Stats{};
	return g_server->stats();
}

uint32_t modbus_stack_free() {
	return g_thread == nullptr ? 0 : osThreadGetStackSpace(g_thread);
}
