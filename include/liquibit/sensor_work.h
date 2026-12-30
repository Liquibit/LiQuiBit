/*
 * Copyright (c) 2026 LiQuiBit
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/**
 * @file
 * @brief Work queue of the sensor and ADC reads.
 *
 * Sensor reads can block for the conversion time of the sensor, up to
 * hundreds of milliseconds. They run on this dedicated work queue, so that
 * neither the Sub-IoT scheduler thread nor the system work queue (status LED,
 * buttons) wait for them.
 */

#ifndef LIQUIBIT_SENSOR_WORK_H_
#define LIQUIBIT_SENSOR_WORK_H_

#include <zephyr/kernel.h>

/**
 * @brief Submit a work item to the sensor work queue.
 *
 * @param work Work item, which reads a sensor.
 *
 * @return The return value of k_work_submit_to_queue().
 */
int sensor_work_submit(struct k_work *work);

#endif /* LIQUIBIT_SENSOR_WORK_H_ */
