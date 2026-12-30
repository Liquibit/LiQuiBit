/*
 * Copyright (c) 2026 LiQuiBit
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * Ambient light, measured with the VEML7700 sensor: periodically, and in
 * light detection mode every few seconds to check the high and low
 * thresholds. The sensor is read on the sensor work queue and the results
 * are handled by a Sub-IoT task.
 *
 * The integration time and gain of the configuration file are applied to the
 * sensor. The persistence and power saving mode fields are kept for
 * compatibility: the sensor is polled and powered down between measurements.
 */

#include <errno.h>

#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/i2c.h>
#include <zephyr/drivers/sensor.h>
#include <zephyr/drivers/sensor/veml7700.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/spinlock.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/util.h>
#include <zephyr/toolchain.h>

#include <liquibit/d7_file.h>
#include <liquibit/little_queue.h>
#include <liquibit/sensor_work.h>

#include "d7ap_fs.h"
#include "scheduler.h"
#include "sensor_files.h"
#include "timer.h"

LOG_MODULE_DECLARE(push7_button, LOG_LEVEL_INF);

#define TESTMODE_LIGHT_INTERVAL_SEC 30
#define DEFAULT_LIGHT_INTERVAL_SEC  (5 * 60)

/* VEML7700 register values, as stored in the configuration file */
#define ALS_IT_25MS      0x0C
#define ALS_IT_50MS      0x08
#define ALS_IT_100MS     0x00
#define ALS_IT_200MS     0x01
#define ALS_IT_400MS     0x02
#define ALS_IT_800MS     0x03
#define ALS_GAIN_X1      0x00
#define ALS_GAIN_X2      0x01
#define ALS_GAIN_D8      0x02
#define ALS_GAIN_D4      0x03
#define ALS_PERS_1       0x00
#define ALS_POWER_MODE_2 0x01

/*
 * Unit of the light level of the light file, kept from the original firmware
 * for compatibility with the gateways: the periodic measurements report it
 * in 0.1 lux, the threshold crossings of the light detection mode in
 * 0.001 lux.
 */
#define PERIODIC_LUX_SCALE  10U
#define THRESHOLD_LUX_SCALE 1000U

/* Measurement requests and results */
#define REQ_PERIODIC    BIT(0)
#define REQ_CHECK       BIT(1)
#define REQ_THRESH_HIGH BIT(2)
#define REQ_THRESH_LOW  BIT(3)

#if DT_HAS_COMPAT_STATUS_OKAY(vishay_veml7700) && defined(CONFIG_VEML7700)
#define HAS_VEML7700 1
static const struct device *const veml7700 = DEVICE_DT_GET_ONE(vishay_veml7700);
static const struct device *const veml7700_bus =
	DEVICE_DT_GET(DT_BUS(DT_COMPAT_GET_ANY_STATUS_OKAY(vishay_veml7700)));
#else
#define HAS_VEML7700 0
#endif

struct light_file {
	uint32_t light_level; /* 0.1 lux, or 0.001 lux for threshold crossings */
	uint16_t light_level_raw;
	uint8_t threshold_high_triggered;
	uint8_t threshold_low_triggered;
} __packed;

struct light_config_file {
	uint32_t interval;
	uint8_t integration_time;
	uint8_t persistence_protect_number;
	uint8_t gain;
	uint16_t threshold_high;
	uint16_t threshold_low;
	uint8_t light_detection_mode;
	uint8_t low_power_mode;
	uint8_t interrupt_check_interval;
	uint8_t threshold_menu_offset;
	uint8_t enabled;
} __packed;

BUILD_ASSERT(sizeof(struct light_file) == 8);
BUILD_ASSERT(sizeof(struct light_config_file) == 16);

static struct light_config_file light_config_file_cached = {
	.interval = DEFAULT_LIGHT_INTERVAL_SEC,
	.integration_time = ALS_IT_100MS,
	.persistence_protect_number = ALS_PERS_1,
	.gain = ALS_GAIN_X1,
	.threshold_high = 4000,
	.threshold_low = 100,
	.light_detection_mode = false,
	.low_power_mode = ALS_POWER_MODE_2,
	.interrupt_check_interval = 2,
	.threshold_menu_offset = 50,
	.enabled = true,
};

static bool light_file_transmit_state;
static bool light_config_file_transmit_state;
static bool test_mode_state;
static bool prev_high_trigger_state;
static bool prev_low_trigger_state;

/* Shared with the work queue */
static atomic_t requests;
static atomic_t results;
static atomic_t settings;

/* Result of the last measurement, written by the work queue */
static struct k_spinlock result_lock;
static int result_error;
static uint16_t result_counts;
static uint8_t result_gain;
static uint8_t result_it;

static void measurement_task(void *arg);
static void check_task(void *arg);

/* Index of an integration time in enum veml7700_als_it */
static uint8_t it_index(uint8_t integration_time)
{
	switch (integration_time) {
	case ALS_IT_25MS:
		return VEML7700_ALS_IT_25;
	case ALS_IT_50MS:
		return VEML7700_ALS_IT_50;
	case ALS_IT_200MS:
		return VEML7700_ALS_IT_200;
	case ALS_IT_400MS:
		return VEML7700_ALS_IT_400;
	case ALS_IT_800MS:
		return VEML7700_ALS_IT_800;
	default:
		return VEML7700_ALS_IT_100;
	}
}

static uint8_t gain_value(uint8_t gain)
{
	return (gain <= ALS_GAIN_D4) ? gain : ALS_GAIN_X1;
}

/*
 * Light level in lux divided by scale, rounded. The resolution is 0.0036 lux
 * per count with a gain of 2 and an integration time of 800 ms, and doubles
 * when the gain or the integration time halves. Above 100 counts, the
 * non-linearity correction polynomial of the VEML7700 application note is
 * applied, as the original firmware did.
 */
static uint32_t counts_to_lux(uint16_t counts, uint8_t gain, uint8_t it, uint32_t scale)
{
	static const uint8_t gain_shift[] = {
		[ALS_GAIN_X1] = 1,
		[ALS_GAIN_X2] = 0,
		[ALS_GAIN_D8] = 4,
		[ALS_GAIN_D4] = 3,
	};
	/* Resolution in 0.0001 lux per count */
	uint32_t resolution = 36U << (gain_shift[gain] + (VEML7700_ALS_IT_800 - it));
	float lux = (float)counts * (float)resolution * 0.0001f;
	float scaled;

	if (counts > 100U) {
		lux *= 1.0023f + lux * (8.1488e-5f + lux * (-9.3924e-9f + lux * 6.0135e-13f));
	}

	scaled = (lux * (float)scale) + 0.5f;
	if (scaled >= 4294967295.0f) {
		return UINT32_MAX;
	}

	return (uint32_t)scaled;
}

static void read_config(void)
{
	(void)d7_file_read(LIGHT_CONFIG_FILE_ID, &light_config_file_cached,
			   sizeof(light_config_file_cached));
}

static void write_config(void)
{
	(void)d7_file_write(LIGHT_CONFIG_FILE_ID, &light_config_file_cached,
			    sizeof(light_config_file_cached));
}

static void queue_config(void)
{
	(void)little_queue_add_file(LIGHT_CONFIG_FILE_ID, (const uint8_t *)&light_config_file_cached,
				    sizeof(light_config_file_cached));
}

static void apply_settings(void)
{
	uint8_t gain = gain_value(light_config_file_cached.gain);
	uint8_t it = it_index(light_config_file_cached.integration_time);

	atomic_set(&settings, (atomic_val_t)(gain | (it << 8)));
}

static bool measurement_enabled(void)
{
	return (light_config_file_cached.enabled != 0U) && light_config_file_transmit_state;
}

static bool detection_active(void)
{
	return measurement_enabled() && (light_config_file_cached.light_detection_mode != 0U);
}

static void schedule_measurement(void)
{
	/* Also called at the end of a measurement, the sensor may be disabled by then */
	if ((!measurement_enabled() && !test_mode_state) ||
	    (light_config_file_cached.interval == 0U)) {
		return;
	}

	(void)timer_post_task_delay(&measurement_task,
				    d7_file_interval_ticks(light_config_file_cached.interval));
}

static void schedule_check(void)
{
	(void)timer_post_task_delay(
		&check_task,
		d7_file_interval_ticks(MAX(light_config_file_cached.interrupt_check_interval, 1U)));
}

static int read_sensor(uint8_t gain, uint8_t it, uint16_t *counts)
{
#if HAS_VEML7700
	struct sensor_value value = {0};
	int ret;

	/* A sensor which did not answer at boot may do so now */
	if (!device_is_ready(veml7700) && (device_init(veml7700) != 0)) {
		(void)i2c_recover_bus(veml7700_bus);
		return -ENODEV;
	}

	value.val1 = gain;
	ret = sensor_attr_set(veml7700, SENSOR_CHAN_LIGHT,
			      (enum sensor_attribute)SENSOR_ATTR_VEML7700_GAIN, &value);
	if (ret == 0) {
		value.val1 = it;
		ret = sensor_attr_set(veml7700, SENSOR_CHAN_LIGHT,
				      (enum sensor_attribute)SENSOR_ATTR_VEML7700_ITIME, &value);
	}
	if (ret == 0) {
		ret = sensor_sample_fetch_chan(veml7700, SENSOR_CHAN_LIGHT);
	}
	if (ret == 0) {
		ret = sensor_channel_get(veml7700,
					 (enum sensor_channel)SENSOR_CHAN_VEML7700_RAW_COUNTS,
					 &value);
	}
	if (ret != 0) {
		/* A sensor which was read during a reset can keep SDA low */
		(void)i2c_recover_bus(veml7700_bus);
		return ret;
	}

	*counts = (uint16_t)value.val1;

	return 0;
#else
	ARG_UNUSED(gain);
	ARG_UNUSED(it);
	ARG_UNUSED(counts);

	return -ENODEV;
#endif
}

static void result_task(void *arg);

static void measure_handler(struct k_work *work)
{
	atomic_val_t pending = atomic_clear(&requests);
	atomic_val_t setting = atomic_get(&settings);
	uint8_t gain = (uint8_t)(setting & 0xFF);
	uint8_t it = (uint8_t)((setting >> 8) & 0xFF);
	uint16_t counts = 0U;
	k_spinlock_key_t key;
	int ret;

	ARG_UNUSED(work);

	if (pending == 0) {
		return;
	}

	ret = read_sensor(gain, it, &counts);

	key = k_spin_lock(&result_lock);
	result_error = ret;
	result_counts = counts;
	result_gain = gain;
	result_it = it;
	k_spin_unlock(&result_lock, key);

	(void)atomic_or(&results, pending);
	(void)sched_post_task(&result_task);
}

static K_WORK_DEFINE(measure_work, measure_handler);

static void request_measurement(atomic_val_t request)
{
	(void)atomic_or(&requests, request);
	(void)sensor_work_submit(&measure_work);
}

static void write_light_file(uint16_t counts, uint8_t gain, uint8_t it, uint32_t scale, bool high,
			     bool low)
{
	const struct light_file light_file = {
		.light_level = counts_to_lux(counts, gain, it, scale),
		.light_level_raw = counts,
		.threshold_high_triggered = high ? 1U : 0U,
		.threshold_low_triggered = low ? 1U : 0U,
	};

	if (d7_file_write(LIGHT_FILE_ID, &light_file, sizeof(light_file)) != 0) {
		schedule_measurement();
	}
}

static void handle_check(uint16_t counts, uint8_t gain, uint8_t it)
{
	bool high_triggered = (counts > light_config_file_cached.threshold_high);
	bool low_triggered = (counts < light_config_file_cached.threshold_low);

	if ((high_triggered != prev_high_trigger_state) ||
	    (low_triggered != prev_low_trigger_state)) {
		LOG_INF("Light threshold: high %d, low %d, value %u", high_triggered,
			low_triggered, counts);
		prev_high_trigger_state = high_triggered;
		prev_low_trigger_state = low_triggered;
		write_light_file(counts, gain, it, THRESHOLD_LUX_SCALE, high_triggered,
				 low_triggered);
	}
}

static void handle_threshold(uint16_t counts, bool high_threshold)
{
	uint16_t offset = light_config_file_cached.threshold_menu_offset;
	uint16_t threshold;

	/* Keep a margin with the current light level */
	if (high_threshold) {
		threshold = (counts > offset) ? (counts - offset) : 0U;
		if (light_config_file_cached.threshold_high != threshold) {
			light_config_file_cached.threshold_high = threshold;
			write_config();
		}
	} else {
		threshold = ((UINT16_MAX - counts) > offset) ? (counts + offset) : UINT16_MAX;
		if (light_config_file_cached.threshold_low != threshold) {
			light_config_file_cached.threshold_low = threshold;
			write_config();
		}
	}
}

static void result_task(void *arg)
{
	atomic_val_t done = atomic_clear(&results);
	k_spinlock_key_t key;
	uint16_t counts;
	uint8_t gain;
	uint8_t it;
	int err;

	ARG_UNUSED(arg);

	key = k_spin_lock(&result_lock);
	err = result_error;
	counts = result_counts;
	gain = result_gain;
	it = result_it;
	k_spin_unlock(&result_lock, key);

	if (err != 0) {
		LOG_ERR("Light measurement failed (%d)", err);
	}

	if ((done & REQ_PERIODIC) != 0) {
		if (err == 0) {
			/* Writing the file transmits it and schedules the next measurement */
			write_light_file(counts, gain, it, PERIODIC_LUX_SCALE, false, false);
		} else {
			schedule_measurement();
		}
	}

	if ((done & REQ_CHECK) != 0) {
		if (err == 0) {
			handle_check(counts, gain, it);
		}
		if (detection_active()) {
			schedule_check();
		}
	}

	if ((err == 0) && ((done & REQ_THRESH_HIGH) != 0)) {
		handle_threshold(counts, true);
	}

	if ((err == 0) && ((done & REQ_THRESH_LOW) != 0)) {
		handle_threshold(counts, false);
	}
}

static void measurement_task(void *arg)
{
	ARG_UNUSED(arg);

	request_measurement(REQ_PERIODIC);
}

static void check_task(void *arg)
{
	ARG_UNUSED(arg);

	request_measurement(REQ_CHECK);
}

static void update_schedule(void)
{
	if (measurement_enabled()) {
		schedule_measurement();
	} else {
		(void)timer_cancel_task(&measurement_task);
	}

	if (detection_active()) {
		schedule_check();
	} else {
		(void)timer_cancel_task(&check_task);
	}
}

static void file_modified_callback(uint8_t file_id)
{
	if (file_id == LIGHT_CONFIG_FILE_ID) {
		read_config();
		apply_settings();
		update_schedule();

		if (light_config_file_transmit_state) {
			queue_config();
		}
	} else if (file_id == LIGHT_FILE_ID) {
		struct light_file light_file;

		if (d7_file_read(LIGHT_FILE_ID, &light_file, sizeof(light_file)) == 0) {
			(void)little_queue_add_file(LIGHT_FILE_ID, (const uint8_t *)&light_file,
						    sizeof(light_file));
		}

		schedule_measurement();
	}
}

int light_files_initialize(void)
{
	int ret;

	ret = sched_register_task(&measurement_task);
	if (ret == 0) {
		ret = sched_register_task(&check_task);
	}
	if (ret == 0) {
		ret = sched_register_task(&result_task);
	}
	if (ret != 0) {
		return ret;
	}

	/* File errors are logged: carry on with the default configuration */
	(void)d7_file_init_config(LIGHT_CONFIG_FILE_ID, &light_config_file_cached,
				  sizeof(light_config_file_cached));
	(void)d7_file_init_data(LIGHT_FILE_ID, sizeof(struct light_file));

	if (!HAS_VEML7700) {
		LOG_WRN("No light sensor");
	}

	apply_settings();

	(void)d7ap_fs_register_file_modified_callback(LIGHT_CONFIG_FILE_ID,
						      &file_modified_callback);
	(void)d7ap_fs_register_file_modified_callback(LIGHT_FILE_ID, &file_modified_callback);

	return 0;
}

void light_file_transmit_config_file(void)
{
	read_config();
	queue_config();
}

void light_file_execute_measurement(void)
{
	request_measurement(REQ_PERIODIC);
}

void light_file_set_measure_state(bool enable)
{
	(void)timer_cancel_task(&measurement_task);
	light_file_transmit_state = enable;
	light_config_file_transmit_state = enable;
	update_schedule();
}

void light_file_set_test_mode(bool enable)
{
	/* In test mode, the light is measured every 30 seconds */
	if (test_mode_state == enable) {
		return;
	}

	test_mode_state = enable;
	(void)timer_cancel_task(&measurement_task);

	if (enable) {
		light_config_file_cached.interval = TESTMODE_LIGHT_INTERVAL_SEC;
		light_config_file_cached.enabled = true;
		schedule_measurement();
	} else {
		read_config();
		schedule_measurement();
	}
}

bool light_file_is_enabled(void)
{
	return light_config_file_cached.enabled != 0U;
}

void light_file_set_enabled(bool enable)
{
	if ((light_config_file_cached.enabled != 0U) != enable) {
		light_config_file_cached.enabled = enable;
		write_config();
	}
}

void light_file_set_interval(uint32_t interval)
{
	if (light_config_file_cached.interval != interval) {
		light_config_file_cached.interval = interval;
		write_config();
	}
}

void light_file_set_light_detection_mode(bool state)
{
	if ((light_config_file_cached.light_detection_mode != 0U) != state) {
		light_config_file_cached.light_detection_mode = state;
		write_config();
	}
}

bool light_file_get_light_detection_mode(void)
{
	return light_config_file_cached.light_detection_mode != 0U;
}

void light_file_set_current_light_as_threshold(bool high_threshold)
{
	request_measurement(high_threshold ? REQ_THRESH_HIGH : REQ_THRESH_LOW);
}
