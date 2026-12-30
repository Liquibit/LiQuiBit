/*
 * Copyright (c) 2026 LiQuiBit
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <zephyr/logging/log.h>
#include <zephyr/toolchain.h>

#include <liquibit/battery.h>
#include <liquibit/d7_file.h>
#include <liquibit/device_state_file.h>
#include <liquibit/little_queue.h>
#include <liquibit/network_manager.h>

#include "d7ap_fs.h"
#include "scheduler.h"
#include "timer.h"

LOG_MODULE_DECLARE(liquibit, CONFIG_LIQUIBIT_LOG_LEVEL);

#define TESTMODE_STATE_INTERVAL_SEC 30
#define DEFAULT_STATE_INTERVAL_SEC  (5 * 60)
#define HIGH_TX_POWER               17
#define LOW_TX_POWER                15

struct device_state_file {
	uint16_t battery_voltage;
	uint8_t hw_version;
	uint8_t sw_version;
} __packed;

struct device_state_config_file {
	uint32_t interval;
	uint8_t led_flash_state;
	uint8_t enabled;
	uint8_t tx_power;
} __packed;

BUILD_ASSERT(sizeof(struct device_state_file) == 4);
BUILD_ASSERT(sizeof(struct device_state_config_file) == 7);

static struct device_state_config_file device_state_config_file_cached = {
	.interval = DEFAULT_STATE_INTERVAL_SEC,
	.led_flash_state = true,
	.enabled = true,
	.tx_power = CONFIG_LIQUIBIT_DEFAULT_TX_POWER,
};

static bool device_state_file_transmit_state;
static bool device_state_config_file_transmit_state;
static bool test_mode_state;

static void measurement_task(void *arg);

static void read_config(void)
{
	(void)d7_file_read(DEVICE_STATE_CONFIG_FILE_ID, &device_state_config_file_cached,
			   sizeof(device_state_config_file_cached));
}

static void write_config(void)
{
	(void)d7_file_write(DEVICE_STATE_CONFIG_FILE_ID, &device_state_config_file_cached,
			    sizeof(device_state_config_file_cached));
}

static void queue_config(void)
{
	(void)little_queue_add_file(DEVICE_STATE_CONFIG_FILE_ID,
				    (const uint8_t *)&device_state_config_file_cached,
				    sizeof(device_state_config_file_cached));
}

static bool measurement_enabled(void)
{
	return (device_state_config_file_cached.enabled != 0U) && device_state_file_transmit_state;
}

static void schedule_measurement(void)
{
	/* Also called at the end of a measurement, the sensor may be disabled by then */
	if ((!measurement_enabled() && !test_mode_state) ||
	    (device_state_config_file_cached.interval == 0U)) {
		return;
	}

	(void)timer_post_task_delay(
		&measurement_task, d7_file_interval_ticks(device_state_config_file_cached.interval));
}

static void measurement_task(void *arg)
{
	ARG_UNUSED(arg);

	battery_measure();
}

static void measurement_done_task(void *arg)
{
	int voltage = battery_get_voltage_mv();
	struct device_state_file device_state_file = {
		.hw_version = 0,
		.sw_version = 0,
	};

	ARG_UNUSED(arg);

	if (voltage < 0) {
		/* Keep the periodic measurement going */
		LOG_ERR("No battery voltage (%d)", voltage);
		schedule_measurement();
		return;
	}

	device_state_file.battery_voltage = (uint16_t)voltage;

	/* Writing the file transmits it and schedules the next measurement */
	if (d7_file_write(DEVICE_STATE_FILE_ID, &device_state_file, sizeof(device_state_file)) !=
	    0) {
		schedule_measurement();
	}
}

static void file_modified_callback(uint8_t file_id)
{
	if (file_id == DEVICE_STATE_CONFIG_FILE_ID) {
		read_config();

		if (measurement_enabled()) {
			schedule_measurement();
		} else {
			(void)timer_cancel_task(&measurement_task);
		}

		little_queue_set_led_state(device_state_config_file_cached.led_flash_state != 0U);
		network_manager_set_tx_power(device_state_config_file_cached.tx_power);

		if (device_state_config_file_transmit_state) {
			queue_config();
		}
	} else if (file_id == DEVICE_STATE_FILE_ID) {
		struct device_state_file device_state_file;

		if (d7_file_read(DEVICE_STATE_FILE_ID, &device_state_file,
				 sizeof(device_state_file)) == 0) {
			(void)little_queue_add_file(DEVICE_STATE_FILE_ID,
						    (const uint8_t *)&device_state_file,
						    sizeof(device_state_file));
		}

		schedule_measurement();
	}
}

int device_state_files_initialize(void)
{
	int ret;

	/* File errors are logged: carry on with the default configuration */
	(void)d7_file_init_config(DEVICE_STATE_CONFIG_FILE_ID, &device_state_config_file_cached,
				  sizeof(device_state_config_file_cached));
	(void)d7_file_init_data(DEVICE_STATE_FILE_ID, sizeof(struct device_state_file));

	ret = battery_init(&measurement_done_task);
	if (ret != 0) {
		return ret;
	}

	/* Apply the configuration */
	little_queue_set_led_state(device_state_config_file_cached.led_flash_state != 0U);
	network_manager_set_tx_power(device_state_config_file_cached.tx_power);

	(void)d7ap_fs_register_file_modified_callback(DEVICE_STATE_CONFIG_FILE_ID,
						      &file_modified_callback);
	(void)d7ap_fs_register_file_modified_callback(DEVICE_STATE_FILE_ID,
						      &file_modified_callback);

	return sched_register_task(&measurement_task);
}

void device_state_file_transmit_config_file(void)
{
	read_config();
	queue_config();
}

void device_state_file_execute_measurement(void)
{
	battery_measure();
}

void device_state_file_set_measure_state(bool enable)
{
	(void)timer_cancel_task(&measurement_task);
	device_state_file_transmit_state = enable;
	device_state_config_file_transmit_state = enable;

	if (measurement_enabled()) {
		schedule_measurement();
	}
}

void device_state_file_set_test_mode(bool enable)
{
	/* In test mode, the state is measured every 30 seconds */
	if (test_mode_state == enable) {
		return;
	}

	test_mode_state = enable;
	(void)timer_cancel_task(&measurement_task);

	if (enable) {
		device_state_config_file_cached.interval = TESTMODE_STATE_INTERVAL_SEC;
		device_state_config_file_cached.enabled = true;
		schedule_measurement();
	} else {
		read_config();
		if ((device_state_config_file_cached.enabled != 0U) &&
		    device_state_config_file_transmit_state) {
			schedule_measurement();
		}
	}
}

bool device_state_file_is_enabled(void)
{
	return device_state_config_file_cached.enabled != 0U;
}

bool device_state_file_is_led_enabled(void)
{
	return device_state_config_file_cached.led_flash_state != 0U;
}

void device_state_file_set_led_enabled(bool state)
{
	if ((device_state_config_file_cached.led_flash_state != 0U) != state) {
		device_state_config_file_cached.led_flash_state = state;
		write_config();
	}
}

void device_state_file_set_enabled(bool enable)
{
	if ((device_state_config_file_cached.enabled != 0U) != enable) {
		device_state_config_file_cached.enabled = enable;
		write_config();
	}
}

void device_state_file_set_interval(uint32_t interval)
{
	if (device_state_config_file_cached.interval != interval) {
		device_state_config_file_cached.interval = interval;
		write_config();
	}
}

void device_state_file_set_high_tx_power_state(bool enable_high_tx_power)
{
	device_state_config_file_cached.tx_power =
		enable_high_tx_power ? HIGH_TX_POWER : LOW_TX_POWER;
	write_config();
}

bool device_state_file_get_high_tx_power_state(void)
{
	return device_state_config_file_cached.tx_power == HIGH_TX_POWER;
}
