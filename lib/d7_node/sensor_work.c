/*
 * Copyright (c) 2026 LiQuiBit
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <zephyr/init.h>
#include <zephyr/kernel.h>

#include <liquibit/sensor_work.h>

/*
 * The next measurement is only scheduled when the previous one returns, and drivers such as the ADC
 * wait without a limit. The work queue is essential: the device restarts when it has to be aborted.
 * This is much longer than a measurement in which each transfer fails.
 */
#define SENSOR_WORK_TIMEOUT_MS 30000U

static K_THREAD_STACK_DEFINE(sensor_work_stack, CONFIG_LIQUIBIT_SENSOR_WORKQ_STACK_SIZE);
static struct k_work_q sensor_work_q;

int sensor_work_submit(struct k_work *work)
{
	return k_work_submit_to_queue(&sensor_work_q, work);
}

static int sensor_work_init(void)
{
	const struct k_work_queue_config config = {
		.name = "sensor_workq",
		.essential = true,
		.work_timeout_ms = SENSOR_WORK_TIMEOUT_MS,
	};

	k_work_queue_start(&sensor_work_q, sensor_work_stack,
			   K_THREAD_STACK_SIZEOF(sensor_work_stack),
			   CONFIG_LIQUIBIT_SENSOR_WORKQ_PRIORITY, &config);

	return 0;
}

SYS_INIT(sensor_work_init, POST_KERNEL, CONFIG_APPLICATION_INIT_PRIORITY);
