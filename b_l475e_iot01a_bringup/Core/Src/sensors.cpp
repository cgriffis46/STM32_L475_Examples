/*
 * sensors.cpp — the board's HTS221 (humidity, temperature; I2C 0x5F) and
 * LPS22HB (pressure; 0x5D) and VL53L0X (time of flight, the distance to
 * what the board faces; 0x29) on I2C2, through isensor's hts221, lps35hw
 * and vl53l0x
 * drivers (the LPS22HB has the LPS35HW's registers: lps35hw's
 * lps22hb_ref_test checks the driver against ST's lps22hb-pid) on
 * itransport's Stm32HalI2CTransport (interrupt transfers, a CMSIS-RTOS2
 * mutex for the bus, thread flags for the completions).
 *
 * One thread runs the three drivers' main() every SENSOR_POLL_MS: each is a
 * non-blocking state machine timed by the tick, so none waits for the
 * others. The HTS221 at 1 Hz, read each second; the LPS22HB in one-shot mode,
 * a measurement each second (the driver's period). The VL53L0X ranges by
 * itself every TOF_PERIOD_MS and is polled; its start-up is a script of
 * some 150 bus transfers, two passes each, so its first result comes a few
 * seconds after the others'. A missing or failing one only retries: the
 * other two keep reading. The readings are copied
 * to 32-bit values the other threads read whole.
 *
 * With TOF_REMOTE the VL53L0X is one on a cable, on I2C1 with a mutex of its
 * own, and the board's stays in reset: a cable fault can't hold up I2C2.
 */
#include <math.h>
#include "main.h"
#include "cmsis_os2.h"
#include "board.h"
#include "config.h"
#include "log.h"
#include "sensors.h"
#include "Stm32HalI2CTransport.h"
#include "hts221.h"
#include "lps35hw.h"
#include "vl53l0x.h"
#include "RangeWindow.h"

namespace {

SensorValues g_v = {NAN, NAN, NAN, NAN, false, false, 0, 0, NAN, NAN, 0, NAN, NAN, 255, false, 0, 0};
osThreadId_t g_thread = nullptr;
osMutexId_t g_i2c = nullptr;
#if TOF_REMOTE
osMutexId_t g_tofI2c = nullptr;
I2C_HandleTypeDef *const kTofBus = &hi2c1;
const char *const kTofName = "remote VL53L0X";
#else
osMutexId_t &g_tofI2c = g_i2c;
I2C_HandleTypeDef *const kTofBus = &hi2c2;
const char *const kTofName = "VL53L0X";
#endif
uint32_t g_htsAt = 0, g_lpsAt = 0, g_tofAt = 0;

// The driver counts no restarts itself: each failure passes onFail().
class Tof : public VL53::vl53l0x<Stm32HalI2CTransport> {
public:
	using VL53::vl53l0x<Stm32HalI2CTransport>::vl53l0x;
protected:
	void onFail() override {
		VL53::vl53l0x<Stm32HalI2CTransport>::onFail();
		++g_v.tofRestarts;
	}
};
snow::RangeWindow<TOF_WINDOW> g_window(TOF_WINDOW / 3);

void windowValues() {
	uint16_t mm;
	g_v.tofMedianMm = g_window.median(&mm) ? static_cast<float>(mm) : NAN;
	g_v.tofValidPct = static_cast<float>(g_window.validPct());
}

void sensorThread(void *) {
	osDelay(5);   // the VL53L0X boots after XSHUT rises (1.2 ms at most, general knowledge)
	HTS221::hts221_param_t hp = {};
	hp.odr = HTS221::hts221_odr_1hz;
	hp.period_ms = 1000;
	static HTS221::hts221<Stm32HalI2CTransport> hts(hp, &hi2c2, static_cast<uint8_t>(HTS221_I2C_ADDR), g_i2c);
	LPS35HW::lps35hw_param_t lp = {};
	lp.odr = LPS35HW::lps35hw_odr_0hz;   // one-shot: the chip measures when asked
	static LPS35HW::lps35hw<Stm32HalI2CTransport> lps(lp, &hi2c2, static_cast<uint8_t>(LPS35HW_ADDR), g_i2c);

	VL53::vl53l0x_param_t tp = {};
	// The board's: pull-ups to 3.3 V. Adafruit's breakout: to its 2.8 V behind
	// level shifters (general knowledge).
	tp.io_2v8 = true;
	tp.timing_budget_us = TOF_BUDGET_US;
	tp.inter_measurement_ms = TOF_PERIOD_MS;
	tp.poll_ms = SENSOR_POLL_MS;
	static Tof tof(tp, kTofBus, static_cast<uint8_t>(VL53L0X_I2C_ADDR), g_tofI2c);
	uint32_t slotAt = osKernelGetTickCount();   // the last window slot filled

	bool htsSeen = false, lpsSeen = false, tofSeen = false;
	for (;;) {
		const uint32_t now = osKernelGetTickCount();
		hts.main(now);
		lps.main(now);
		tof.main(now);
		if (hts.newData()) {
			g_v.tempC = hts.getTemperature();
			g_v.humidityPct = hts.getHumidity();
			g_htsAt = now;
			++g_v.htsReadings;
			if (!htsSeen) {
				htsSeen = true;
				char a[24], b[24];
				log_printf("[sensors] HTS221: %s C, %s %%RH", log_num(g_v.tempC, 1, a), log_num(g_v.humidityPct, 1, b));
			}
		}
		if (lps.newData()) {
			float t, p;
			lps.tempPressure(&t, &p);
			g_v.lpsTempC = t;
			g_v.pressureHpa = p;
			g_lpsAt = now;
			++g_v.lpsReadings;
			if (!lpsSeen) {
				lpsSeen = true;
				char a[24], b[24];
				log_printf("[sensors] LPS22HB: %s hPa, %s C", log_num(p, 2, a), log_num(t, 1, b));
			}
		}
		if (tof.newData()) {
			const VL53::vl53l0x_result_t r = tof.result();
			g_v.tofMm = r.status == 0 ? static_cast<float>(r.distance_mm) : NAN;
			g_v.tofSignal = static_cast<float>(r.signal_kcps);
			g_v.tofAmbient = static_cast<float>(r.ambient_kcps);
			g_v.tofStatus = r.status;
			g_tofAt = slotAt = now;
			++g_v.tofReadings;
			if (r.status == 0) g_window.add(r.distance_mm); else g_window.addMissing();
			windowValues();
			if (!tofSeen) {
				tofSeen = true;
				char a[24];
				log_printf("[sensors] %s: %s mm (%s), signal %lu kcps, ambient %lu", kTofName, log_num(g_v.tofMm, 0, a),
				           VL53::vl53l0x_status_text(r.status), static_cast<unsigned long>(r.signal_kcps),
				           static_cast<unsigned long>(r.ambient_kcps));
			}
		} else if (g_v.tofReadings != 0 && now - slotAt >= 2 * TOF_PERIOD_MS) {
			slotAt += TOF_PERIOD_MS;   // no result: an empty slot, so old readings leave the median
			g_window.addMissing();
			windowValues();
		}
		const bool tofOk = g_v.tofReadings != 0 && now - g_tofAt < SENSOR_STALE_MS;
		if (!tofOk && g_v.tofOk) log_printf("[sensors] %s: no result for %lu ms", kTofName, static_cast<unsigned long>(SENSOR_STALE_MS));
		if (!tofOk) {
			g_v.tofMm = g_v.tofSignal = g_v.tofAmbient = NAN;
			g_v.tofStatus = 255;
		}
		g_v.tofOk = tofOk;
		const bool htsOk = g_v.htsReadings != 0 && now - g_htsAt < SENSOR_STALE_MS;
		const bool lpsOk = g_v.lpsReadings != 0 && now - g_lpsAt < SENSOR_STALE_MS;
		if (!htsOk && g_v.htsOk) log_printf("[sensors] HTS221: no reading for %lu ms", static_cast<unsigned long>(SENSOR_STALE_MS));
		if (!lpsOk && g_v.lpsOk) log_printf("[sensors] LPS22HB: no reading for %lu ms", static_cast<unsigned long>(SENSOR_STALE_MS));
		if (!htsOk) g_v.tempC = g_v.humidityPct = NAN;
		if (!lpsOk) g_v.pressureHpa = g_v.lpsTempC = NAN;
		g_v.htsOk = htsOk;
		g_v.lpsOk = lpsOk;
		osDelay(SENSOR_POLL_MS);
	}
}

} // namespace

void sensors_start() {
	if (!board_i2c2_init()) {
		log_printf("[sensors] I2C2 didn't start: no sensors");
		return;
	}
	osMutexAttr_t m = {};
	m.name = "i2c2";
	m.attr_bits = osMutexPrioInherit;
	g_i2c = osMutexNew(&m);
#if TOF_REMOTE
	// Without I2C1 or its mutex the driver only retries: the other two still read.
	if (!board_i2c1_init()) log_printf("[sensors] I2C1 didn't start: no remote VL53L0X");
	m.name = "i2c1";
	g_tofI2c = osMutexNew(&m);
	if (g_tofI2c == nullptr) log_printf("[sensors] no mutex for I2C1 (FreeRTOS heap)");
#endif
	osThreadAttr_t a = {};
	a.name = "sensors";
	a.stack_size = 1536;
	a.priority = osPriorityNormal;
	if (g_i2c == nullptr || (g_thread = osThreadNew(sensorThread, nullptr, &a)) == nullptr) {
		log_printf("[sensors] no thread or mutex (FreeRTOS heap)");
		return;
	}
	log_printf("[sensors] I2C2 at 100 kHz: HTS221 at 0x5F, LPS22HB at 0x5D%s", TOF_REMOTE ? "" : ", VL53L0X at 0x29");
#if TOF_REMOTE
	log_printf("[sensors] I2C1 (D15 SCL, D14 SDA) at 100 kHz: VL53L0X at 0x29, XSHUT D2; the board's own is off");
#endif
}

SensorValues sensors_values() {
	return g_v;
}

void sensors_stats() {
	const SensorValues v = g_v;
	char a[24], b[24], c[24], d[24], e[24];
	log_printf("[stats] sensors: HTS221 %s %s C %s %%RH (%lu readings), LPS22HB %s %s hPa %s C (%lu)",
	           v.htsOk ? "ok" : "NONE", log_num(v.tempC, 1, a), log_num(v.humidityPct, 1, b),
	           static_cast<unsigned long>(v.htsReadings), v.lpsOk ? "ok" : "NONE", log_num(v.pressureHpa, 2, c),
	           log_num(v.lpsTempC, 1, d), static_cast<unsigned long>(v.lpsReadings));
	log_printf("[stats] tof: %s %s %s mm, median %s, %s %% valid, status %lu, sig %s amb %s",
	           kTofName, v.tofOk ? "ok" : "NONE", log_num(v.tofMm, 0, a), log_num(v.tofMedianMm, 0, b), log_num(v.tofValidPct, 0, c),
	           static_cast<unsigned long>(v.tofStatus), log_num(v.tofSignal, 0, d), log_num(v.tofAmbient, 0, e));
	log_printf("[stats] tof: %lu results, %lu restarts; sensor thread: %lu B of stack never used",
	           static_cast<unsigned long>(v.tofReadings), static_cast<unsigned long>(v.tofRestarts),
	           static_cast<unsigned long>(g_thread != nullptr ? osThreadGetStackSpace(g_thread) : 0));
}
