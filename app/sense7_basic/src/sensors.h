/*
 * Copyright (c) 2026 LiQuiBit
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * The sensors of the SENSE7, on I2C. The functions block: call them from the
 * sensor work queue.
 */

#ifndef SENSE7_SENSORS_H_
#define SENSE7_SENSORS_H_

#include <stdint.h>

struct pressure_sample {
	int32_t polls;       /* number of times the sensor was asked again for its data */
	int32_t temperature; /* 0.1 degree Celsius */
	int32_t pressure;    /* 0.1 hPa */
};

/* Measure with the BMP5xx. Returns 0, or a negative error code if it does not answer. */
int sensors_read_pressure(struct pressure_sample *sample);

/* Put the BMA400 accelerometer and the STHS34PF80 infrared sensor to sleep */
void sensors_sleep_unused(void);

#endif /* SENSE7_SENSORS_H_ */
