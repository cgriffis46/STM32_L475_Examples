/*
 * sensors.h — the board's HTS221, LPS22HB and VL53L0X on I2C2 (sensors.cpp).
 */
#ifndef BRINGUP_SENSORS_H
#define BRINGUP_SENSORS_H

#include <stdint.h>

/* I2C2 and a thread running the three drivers; logs what it found. */
void sensors_start();

/* The latest readings (NAN until the first, and after a sensor stops
 * answering for SENSOR_STALE_MS). Each field read whole. */
struct SensorValues {
	float tempC;          /* HTS221 */
	float humidityPct;    /* HTS221 */
	float pressureHpa;    /* LPS22HB */
	float lpsTempC;       /* LPS22HB's own temperature */
	bool htsOk, lpsOk;    /* a reading within SENSOR_STALE_MS */
	uint32_t htsReadings, lpsReadings;
	/* The VL53L0X. A result can come without a target: tofOk stays true,
	 * tofMm is NAN and tofStatus says why. */
	float tofMm;          /* the last result's distance, NAN unless valid */
	float tofMedianMm;    /* the median of the last TOF_WINDOW, NAN with too few valid */
	float tofValidPct;    /* of those, the share that found a target */
	float tofSignal;      /* the target's return signal, kcps */
	float tofAmbient;     /* background light, kcps */
	uint32_t tofStatus;   /* ST's range status: 0 valid; 255 none yet */
	bool tofOk;
	uint32_t tofReadings, tofRestarts;
};
SensorValues sensors_values();
void sensors_stats();

#endif /* BRINGUP_SENSORS_H */
