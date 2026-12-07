/*
 * Copyright (c) 2026 LiQuiBit
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/* State changes of the hall effect switch (liquibit,hall-switch node) */

#include <errno.h>

#include <zephyr/devicetree.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/util.h>
#include <zephyr/toolchain.h>

#include <liquibit/d7_file.h>
#include <liquibit/little_queue.h>

#include "d7ap_fs.h"
#include "scheduler.h"
#include "sensor_files.h"

LOG_MODULE_DECLARE(push7_button, LOG_LEVEL_INF);

#define HALL_NODE DT_COMPAT_GET_ANY_STATUS_OKAY(liquibit_hall_switch)

#if DT_NODE_EXISTS(HALL_NODE)
#define HAS_HALL 1
static const struct gpio_dt_spec hall_out = GPIO_DT_SPEC_GET(HALL_NODE, out_gpios);
static const struct gpio_dt_spec hall_supply = GPIO_DT_SPEC_GET_OR(HALL_NODE, supply_gpios, {0});
static struct gpio_callback hall_callback;
#else
#define HAS_HALL 0
#endif

struct hall_effect_file {
	uint8_t mask;
} __packed;

struct hall_effect_config_file {
	uint8_t transmit_mask_0;
	uint8_t transmit_mask_1;
	uint8_t enabled;
} __packed;

BUILD_ASSERT(sizeof(struct hall_effect_file) == 1);
BUILD_ASSERT(sizeof(struct hall_effect_config_file) == 3);

static struct hall_effect_config_file hall_effect_config_file_cached = {
	.transmit_mask_0 = true,
	.transmit_mask_1 = true,
	.enabled = true,
};

static bool hall_effect_file_transmit_state;
static bool hall_effect_config_file_transmit_state;
static bool test_mode_state;

static void read_config(void)
{
	(void)d7_file_read(HALL_EFFECT_CONFIG_FILE_ID, &hall_effect_config_file_cached,
			   sizeof(hall_effect_config_file_cached));
}

static void queue_config(void)
{
	(void)little_queue_add_file(HALL_EFFECT_CONFIG_FILE_ID,
				    (const uint8_t *)&hall_effect_config_file_cached,
				    sizeof(hall_effect_config_file_cached));
}

#if HAS_HALL
static void hall_effect_task(void *arg)
{
	struct hall_effect_file hall_effect_file;
	int level;

	ARG_UNUSED(arg);

	/* Read the level of the input */
	level = gpio_pin_get_dt(&hall_out);
	if (level < 0) {
		LOG_ERR("Cannot read the hall effect switch (%d)", level);
		return;
	}

	hall_effect_file.mask = (level > 0) ? 1U : 0U;
	(void)d7_file_write(HALL_EFFECT_FILE_ID, &hall_effect_file, sizeof(hall_effect_file));
}

static void hall_isr(const struct device *port, struct gpio_callback *cb, gpio_port_pins_t pins)
{
	ARG_UNUSED(port);
	ARG_UNUSED(cb);
	ARG_UNUSED(pins);

	(void)sched_post_task(&hall_effect_task);
}

static int hall_init(void)
{
	int ret;

	if (!gpio_is_ready_dt(&hall_out) ||
	    ((hall_supply.port != NULL) && !gpio_is_ready_dt(&hall_supply))) {
		return -ENODEV;
	}

	ret = sched_register_task(&hall_effect_task);
	if (ret != 0) {
		return ret;
	}

	/* The switch is always powered */
	if (hall_supply.port != NULL) {
		ret = gpio_pin_configure_dt(&hall_supply, GPIO_OUTPUT_ACTIVE);
		if (ret != 0) {
			return ret;
		}
	}

	ret = gpio_pin_configure_dt(&hall_out, GPIO_INPUT);
	if (ret != 0) {
		return ret;
	}

	gpio_init_callback(&hall_callback, hall_isr, BIT(hall_out.pin));
	ret = gpio_add_callback_dt(&hall_out, &hall_callback);
	if (ret != 0) {
		return ret;
	}

	return gpio_pin_interrupt_configure_dt(&hall_out, GPIO_INT_EDGE_BOTH);
}
#else
static int hall_init(void)
{
	return -ENODEV;
}
#endif /* HAS_HALL */

static void file_modified_callback(uint8_t file_id)
{
	if ((file_id == HALL_EFFECT_CONFIG_FILE_ID) && hall_effect_config_file_transmit_state) {
		read_config();
		queue_config();
	} else if ((file_id == HALL_EFFECT_FILE_ID) && hall_effect_file_transmit_state) {
		struct hall_effect_file hall_effect_file;
		bool transmit;

		if (d7_file_read(HALL_EFFECT_FILE_ID, &hall_effect_file,
				 sizeof(hall_effect_file)) != 0) {
			return;
		}

		transmit = (hall_effect_file.mask != 0U)
				   ? (hall_effect_config_file_cached.transmit_mask_1 != 0U)
				   : (hall_effect_config_file_cached.transmit_mask_0 != 0U);
		if (transmit && (hall_effect_config_file_cached.enabled != 0U)) {
			(void)little_queue_add_file(HALL_EFFECT_FILE_ID,
						    (const uint8_t *)&hall_effect_file,
						    sizeof(hall_effect_file));
		}
	}
}

int hall_effect_files_initialize(void)
{
	int ret;

	/* File errors are logged: carry on with the default configuration */
	(void)d7_file_init_config(HALL_EFFECT_CONFIG_FILE_ID, &hall_effect_config_file_cached,
				  sizeof(hall_effect_config_file_cached));
	(void)d7_file_init_data(HALL_EFFECT_FILE_ID, sizeof(struct hall_effect_file));

	(void)d7ap_fs_register_file_modified_callback(HALL_EFFECT_CONFIG_FILE_ID,
						      &file_modified_callback);
	(void)d7ap_fs_register_file_modified_callback(HALL_EFFECT_FILE_ID,
						      &file_modified_callback);

	ret = hall_init();
	if (ret != 0) {
		LOG_WRN("No hall effect switch (%d)", ret);
	}

	return 0;
}

void hall_effect_file_transmit_config_file(void)
{
	read_config();
	queue_config();
}

void hall_effect_file_set_measure_state(bool enable)
{
	hall_effect_file_transmit_state = enable;
	hall_effect_config_file_transmit_state = enable;
}

void hall_effect_file_set_test_mode(bool enable)
{
	if (test_mode_state == enable) {
		return;
	}

	test_mode_state = enable;
	if (enable) {
		hall_effect_config_file_cached.transmit_mask_0 = true;
		hall_effect_config_file_cached.transmit_mask_1 = true;
		hall_effect_config_file_cached.enabled = true;
	} else {
		read_config();
	}
}

bool hall_effect_file_is_enabled(void)
{
	return hall_effect_config_file_cached.enabled != 0U;
}

void hall_effect_file_set_enabled(bool enable)
{
	if ((hall_effect_config_file_cached.enabled != 0U) != enable) {
		hall_effect_config_file_cached.enabled = enable;
		(void)d7_file_write(HALL_EFFECT_CONFIG_FILE_ID, &hall_effect_config_file_cached,
				    sizeof(hall_effect_config_file_cached));
	}
}
