/*
 * Copyright (c) 2026 LiQuiBit
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * Pressure and temperature, measured periodically. The sensor is read on the
 * sensor work queue and the result is written to the data file by a Sub-IoT
 * task.
 *
 * The other nodes have their humidity in the first value of file 53. The
 * SENSE7 has no humidity sensor: the original firmware sends the number of
 * polls of the pressure sensor there.
 */

#include <stdint.h>

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/spinlock.h>
#include <zephyr/toolchain.h>

#include <liquibit/d7_file.h>
#include <liquibit/little_queue.h>
#include <liquibit/sensor_work.h>

#include "d7ap_fs.h"
#include "pressure_file.h"
#include "scheduler.h"
#include "sensors.h"
#include "timer.h"

LOG_MODULE_DECLARE(sense7_basic, LOG_LEVEL_INF);

#define DEFAULT_PRESSURE_INTERVAL_SEC 20

struct pressure_config_file {
	uint32_t interval;
	uint8_t enabled;
} __packed;

/* The sample is the content of the data file */
BUILD_ASSERT(sizeof(struct pressure_sample) == 12);
BUILD_ASSERT(sizeof(struct pressure_config_file) == 5);

static struct pressure_config_file pressure_config_file_cached = {
	.interval = DEFAULT_PRESSURE_INTERVAL_SEC,
	.enabled = true,
};

static bool transmit_state;

/* Result of the last measurement, written by the work queue */
static struct k_spinlock result_lock;
static int result_error;
static struct pressure_sample result;

static void measurement_task(void *arg);

static bool measurement_enabled(void)
{
	return (pressure_config_file_cached.enabled != 0U) && transmit_state;
}

static void schedule_measurement(void)
{
	/* Also called at the end of a measurement, the sensor may be disabled by then */
	if (!measurement_enabled() || (pressure_config_file_cached.interval == 0U)) {
		return;
	}

	(void)timer_post_task_delay(&measurement_task,
				    d7_file_interval_ticks(pressure_config_file_cached.interval));
}

static void result_task(void *arg)
{
	struct pressure_sample sample;
	k_spinlock_key_t key;
	int err;

	ARG_UNUSED(arg);

	key = k_spin_lock(&result_lock);
	err = result_error;
	sample = result;
	k_spin_unlock(&result_lock, key);

	if (err != 0) {
		LOG_ERR("Pressure measurement failed (%d)", err);
		schedule_measurement();
		return;
	}

	/* Writing the file transmits it and schedules the next measurement */
	if (d7_file_write(PRESSURE_FILE_ID, &sample, sizeof(sample)) != 0) {
		schedule_measurement();
	}
}

static void measure_handler(struct k_work *work)
{
	struct pressure_sample sample = {0};
	k_spinlock_key_t key;
	int err;

	ARG_UNUSED(work);

	err = sensors_read_pressure(&sample);

	key = k_spin_lock(&result_lock);
	result_error = err;
	result = sample;
	k_spin_unlock(&result_lock, key);

	(void)sched_post_task(&result_task);
}

static K_WORK_DEFINE(measure_work, measure_handler);

static void measurement_task(void *arg)
{
	ARG_UNUSED(arg);

	(void)sensor_work_submit(&measure_work);
}

static void file_modified_callback(uint8_t file_id)
{
	if (file_id == PRESSURE_CONFIG_FILE_ID) {
		(void)d7_file_read(PRESSURE_CONFIG_FILE_ID, &pressure_config_file_cached,
				   sizeof(pressure_config_file_cached));

		(void)timer_cancel_task(&measurement_task);
		schedule_measurement();

		if (transmit_state) {
			(void)little_queue_add_file(PRESSURE_CONFIG_FILE_ID,
						    (const uint8_t *)&pressure_config_file_cached,
						    sizeof(pressure_config_file_cached));
		}
	} else if (file_id == PRESSURE_FILE_ID) {
		struct pressure_sample sample;

		if (d7_file_read(PRESSURE_FILE_ID, &sample, sizeof(sample)) == 0) {
			(void)little_queue_add_file(PRESSURE_FILE_ID, (const uint8_t *)&sample,
						    sizeof(sample));
		}

		schedule_measurement();
	}
}

int pressure_files_initialize(void)
{
	int ret;

	/* File errors are logged: carry on with the default configuration */
	(void)d7_file_init_config(PRESSURE_CONFIG_FILE_ID, &pressure_config_file_cached,
				  sizeof(pressure_config_file_cached));
	(void)d7_file_init_data(PRESSURE_FILE_ID, sizeof(struct pressure_sample));

	(void)d7ap_fs_register_file_modified_callback(PRESSURE_CONFIG_FILE_ID,
						      &file_modified_callback);
	(void)d7ap_fs_register_file_modified_callback(PRESSURE_FILE_ID, &file_modified_callback);

	ret = sched_register_task(&measurement_task);
	if (ret == 0) {
		ret = sched_register_task(&result_task);
	}

	return ret;
}

void pressure_file_set_measure_state(bool enable)
{
	(void)timer_cancel_task(&measurement_task);
	transmit_state = enable;
	schedule_measurement();
}
