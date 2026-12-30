/*
 * Copyright (c) 2026 LiQuiBit
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * Humidity and temperature, measured periodically with the HDC1080 sensor
 * (ti,hdc compatible). The sensor is read on the sensor work queue and the
 * result is written to the data file by a Sub-IoT task.
 */

#include <errno.h>

#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/i2c.h>
#include <zephyr/drivers/sensor.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/spinlock.h>
#include <zephyr/toolchain.h>

#include <liquibit/d7_file.h>
#include <liquibit/little_queue.h>
#include <liquibit/sensor_work.h>

#include "d7ap_fs.h"
#include "scheduler.h"
#include "sensor_files.h"
#include "timer.h"

LOG_MODULE_DECLARE(push7_button, LOG_LEVEL_INF);

#define TESTMODE_HUMIDITY_INTERVAL_SEC 30
#define DEFAULT_HUMIDITY_INTERVAL_SEC  (5 * 60)

#if DT_HAS_COMPAT_STATUS_OKAY(ti_hdc) && defined(CONFIG_TI_HDC)
#define HAS_HDC 1
static const struct device *const hdc = DEVICE_DT_GET_ONE(ti_hdc);
static const struct device *const hdc_bus =
	DEVICE_DT_GET(DT_BUS(DT_COMPAT_GET_ANY_STATUS_OKAY(ti_hdc)));
#else
#define HAS_HDC 0
#endif

struct humidity_file {
	int32_t humidity;    /* 0.1 %RH */
	int32_t temperature; /* 0.1 degree Celsius */
} __packed;

struct humidity_config_file {
	uint32_t interval;
	uint8_t enabled;
} __packed;

BUILD_ASSERT(sizeof(struct humidity_file) == 8);
BUILD_ASSERT(sizeof(struct humidity_config_file) == 5);

static struct humidity_config_file humidity_config_file_cached = {
	.interval = DEFAULT_HUMIDITY_INTERVAL_SEC,
	.enabled = true,
};

static bool humidity_file_transmit_state;
static bool humidity_config_file_transmit_state;
static bool test_mode_state;

/* Result of the last measurement, written by the work queue */
static struct k_spinlock result_lock;
static int result_error;
static struct humidity_file result;

static void measurement_task(void *arg);

static void read_config(void)
{
	(void)d7_file_read(HUMIDITY_CONFIG_FILE_ID, &humidity_config_file_cached,
			   sizeof(humidity_config_file_cached));
}

static void write_config(void)
{
	(void)d7_file_write(HUMIDITY_CONFIG_FILE_ID, &humidity_config_file_cached,
			    sizeof(humidity_config_file_cached));
}

static void queue_config(void)
{
	(void)little_queue_add_file(HUMIDITY_CONFIG_FILE_ID,
				    (const uint8_t *)&humidity_config_file_cached,
				    sizeof(humidity_config_file_cached));
}

static bool measurement_enabled(void)
{
	return (humidity_config_file_cached.enabled != 0U) && humidity_file_transmit_state;
}

static void schedule_measurement(void)
{
	/* Also called at the end of a measurement, the sensor may be disabled by then */
	if ((!measurement_enabled() && !test_mode_state) ||
	    (humidity_config_file_cached.interval == 0U)) {
		return;
	}

	(void)timer_post_task_delay(&measurement_task,
				    d7_file_interval_ticks(humidity_config_file_cached.interval));
}

#if HAS_HDC
/* Convert a sensor value to tenths, rounded to the nearest */
static int32_t to_tenths(const struct sensor_value *value)
{
	int64_t milli = sensor_value_to_milli(value);

	return (int32_t)((milli >= 0) ? ((milli + 50) / 100) : ((milli - 50) / 100));
}
#endif

static int read_sensor(struct humidity_file *humidity_file)
{
#if HAS_HDC
	struct sensor_value temperature;
	struct sensor_value humidity;
	int ret;

	/* A sensor which did not answer at boot may do so now */
	if (!device_is_ready(hdc) && (device_init(hdc) != 0)) {
		(void)i2c_recover_bus(hdc_bus);
		return -ENODEV;
	}

	ret = sensor_sample_fetch(hdc);
	if (ret == 0) {
		ret = sensor_channel_get(hdc, SENSOR_CHAN_AMBIENT_TEMP, &temperature);
	}
	if (ret == 0) {
		ret = sensor_channel_get(hdc, SENSOR_CHAN_HUMIDITY, &humidity);
	}
	if (ret != 0) {
		/* A sensor which was read during a reset can keep SDA low */
		(void)i2c_recover_bus(hdc_bus);
		return ret;
	}

	humidity_file->humidity = to_tenths(&humidity);
	humidity_file->temperature = to_tenths(&temperature);

	return 0;
#else
	ARG_UNUSED(humidity_file);

	return -ENODEV;
#endif
}

static void result_task(void *arg)
{
	struct humidity_file humidity_file;
	k_spinlock_key_t key;
	int err;

	ARG_UNUSED(arg);

	key = k_spin_lock(&result_lock);
	err = result_error;
	humidity_file = result;
	k_spin_unlock(&result_lock, key);

	if (err != 0) {
		LOG_ERR("Humidity measurement failed (%d)", err);
		schedule_measurement();
		return;
	}

	/* Writing the file transmits it and schedules the next measurement */
	if (d7_file_write(HUMIDITY_FILE_ID, &humidity_file, sizeof(humidity_file)) != 0) {
		schedule_measurement();
	}
}

static void measure_handler(struct k_work *work)
{
	struct humidity_file humidity_file = {0};
	k_spinlock_key_t key;
	int err;

	ARG_UNUSED(work);

	err = read_sensor(&humidity_file);

	key = k_spin_lock(&result_lock);
	result_error = err;
	result = humidity_file;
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
	if (file_id == HUMIDITY_CONFIG_FILE_ID) {
		read_config();

		if (measurement_enabled()) {
			schedule_measurement();
		} else {
			(void)timer_cancel_task(&measurement_task);
		}

		if (humidity_config_file_transmit_state) {
			queue_config();
		}
	} else if (file_id == HUMIDITY_FILE_ID) {
		struct humidity_file humidity_file;

		if (d7_file_read(HUMIDITY_FILE_ID, &humidity_file, sizeof(humidity_file)) == 0) {
			(void)little_queue_add_file(HUMIDITY_FILE_ID,
						    (const uint8_t *)&humidity_file,
						    sizeof(humidity_file));
		}

		schedule_measurement();
	}
}

int humidity_files_initialize(void)
{
	int ret;

	/* File errors are logged: carry on with the default configuration */
	(void)d7_file_init_config(HUMIDITY_CONFIG_FILE_ID, &humidity_config_file_cached,
				  sizeof(humidity_config_file_cached));
	(void)d7_file_init_data(HUMIDITY_FILE_ID, sizeof(struct humidity_file));

	if (!HAS_HDC) {
		LOG_WRN("No humidity sensor");
	}

	(void)d7ap_fs_register_file_modified_callback(HUMIDITY_CONFIG_FILE_ID,
						      &file_modified_callback);
	(void)d7ap_fs_register_file_modified_callback(HUMIDITY_FILE_ID, &file_modified_callback);

	ret = sched_register_task(&measurement_task);
	if (ret == 0) {
		ret = sched_register_task(&result_task);
	}

	return ret;
}

void humidity_file_transmit_config_file(void)
{
	read_config();
	queue_config();
}

void humidity_file_execute_measurement(void)
{
	(void)sensor_work_submit(&measure_work);
}

void humidity_file_set_measure_state(bool enable)
{
	(void)timer_cancel_task(&measurement_task);
	humidity_file_transmit_state = enable;
	humidity_config_file_transmit_state = enable;

	schedule_measurement();
}

void humidity_file_set_test_mode(bool enable)
{
	/* In test mode, the humidity is measured every 30 seconds */
	if (test_mode_state == enable) {
		return;
	}

	test_mode_state = enable;
	(void)timer_cancel_task(&measurement_task);

	if (enable) {
		humidity_config_file_cached.interval = TESTMODE_HUMIDITY_INTERVAL_SEC;
		humidity_config_file_cached.enabled = true;
		schedule_measurement();
	} else {
		read_config();
		schedule_measurement();
	}
}

bool humidity_file_is_enabled(void)
{
	return humidity_config_file_cached.enabled != 0U;
}

void humidity_file_set_enabled(bool enable)
{
	if ((humidity_config_file_cached.enabled != 0U) != enable) {
		humidity_config_file_cached.enabled = enable;
		write_config();
	}
}

void humidity_file_set_interval(uint32_t interval)
{
	if (humidity_config_file_cached.interval != interval) {
		humidity_config_file_cached.interval = interval;
		write_config();
	}
}
