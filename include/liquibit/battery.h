/*
 * Copyright (c) 2026 LiQuiBit
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/**
 * @file
 * @brief Battery voltage measurement, through the vbatt voltage divider node.
 */

#ifndef LIQUIBIT_BATTERY_H_
#define LIQUIBIT_BATTERY_H_

#include <stdint.h>

#include "scheduler.h"

/**
 * @brief Initialize the battery measurement.
 *
 * Must be called from the Sub-IoT scheduler thread.
 *
 * @param done Sub-IoT task posted when a measurement completes. It is
 *             registered with the scheduler by this function.
 *
 * @return 0 on success, a negative error code otherwise.
 */
int battery_init(task_t done);

/**
 * @brief Start a battery voltage measurement.
 *
 * The measurement runs on the sensor work queue. The task given to
 * battery_init() is posted when it completes, even if it failed.
 */
void battery_measure(void);

/**
 * @brief Get the result of the last measurement.
 *
 * @return Battery voltage in mV, or a negative error code if the
 *         measurement failed or no battery voltage divider is available.
 */
int battery_get_voltage_mv(void);

#endif /* LIQUIBIT_BATTERY_H_ */
