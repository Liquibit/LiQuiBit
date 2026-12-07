/*
 * Copyright (c) 2026 LiQuiBit
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <zephyr/logging/log.h>
#include <zephyr/toolchain.h>

#include <liquibit/button_file.h>
#include <liquibit/buttons.h>
#include <liquibit/d7_file.h>
#include <liquibit/little_queue.h>

#include "d7ap_fs.h"

LOG_MODULE_DECLARE(liquibit, CONFIG_LIQUIBIT_LOG_LEVEL);

struct button_file {
	uint8_t button_id;
	uint8_t mask;
	uint8_t buttons_state;
} __packed;

struct button_config_file {
	uint8_t transmit_mask_0;
	uint8_t transmit_mask_1;
	uint8_t button_control_menu;
	uint8_t enabled;
} __packed;

BUILD_ASSERT(sizeof(struct button_file) == 3);
BUILD_ASSERT(sizeof(struct button_config_file) == 4);

static struct button_config_file button_config_file_cached = {
	.transmit_mask_0 = true,
	.transmit_mask_1 = true,
	.button_control_menu = true,
	.enabled = true,
};

static buttons_callback_t low_level_event_cb;
static bool button_file_transmit_state;
static bool button_config_file_transmit_state;
static bool test_mode_state;

static void read_config(void)
{
	(void)d7_file_read(BUTTON_CONFIG_FILE_ID, &button_config_file_cached,
			   sizeof(button_config_file_cached));
}

static void userbutton_callback(uint8_t button_id, bool pressed, uint8_t buttons_state)
{
	const struct button_file button_file = {
		.button_id = button_id,
		.mask = pressed ? 1U : 0U,
		.buttons_state = buttons_state,
	};

	/* Let the application know first, then write the file */
	if (low_level_event_cb != NULL) {
		low_level_event_cb(button_id, pressed, buttons_state);
	}

	(void)d7_file_write(BUTTON_FILE_ID, &button_file, sizeof(button_file));
}

static void file_modified_callback(uint8_t file_id)
{
	if (file_id == BUTTON_CONFIG_FILE_ID) {
		/* Always report configuration changes */
		read_config();
		if (button_config_file_transmit_state) {
			(void)little_queue_add_file(BUTTON_CONFIG_FILE_ID,
						    (const uint8_t *)&button_config_file_cached,
						    sizeof(button_config_file_cached));
		}
	} else if (file_id == BUTTON_FILE_ID) {
		struct button_file button_file;
		bool transmit;

		if (d7_file_read(BUTTON_FILE_ID, &button_file, sizeof(button_file)) != 0) {
			return;
		}

		transmit = (button_file.mask != 0U) ? (button_config_file_cached.transmit_mask_1 != 0U)
						    : (button_config_file_cached.transmit_mask_0 != 0U);

		if (transmit && button_file_transmit_state &&
		    (button_config_file_cached.enabled != 0U)) {
			(void)little_queue_add_file(BUTTON_FILE_ID, (const uint8_t *)&button_file,
						    sizeof(button_file));
		}
	}
}

int button_files_initialize(void)
{
	int ret;

	/* File errors are logged: carry on with the default configuration */
	(void)d7_file_init_config(BUTTON_CONFIG_FILE_ID, &button_config_file_cached,
				  sizeof(button_config_file_cached));
	(void)d7_file_init_data(BUTTON_FILE_ID, sizeof(struct button_file));

	(void)d7ap_fs_register_file_modified_callback(BUTTON_CONFIG_FILE_ID,
						      &file_modified_callback);
	(void)d7ap_fs_register_file_modified_callback(BUTTON_FILE_ID, &file_modified_callback);

	ret = buttons_init(&userbutton_callback);
	if (ret != 0) {
		LOG_ERR("Cannot initialize the buttons (%d)", ret);
	}

	return ret;
}

void button_file_transmit_config_file(void)
{
	read_config();
	(void)little_queue_add_file(BUTTON_CONFIG_FILE_ID,
				    (const uint8_t *)&button_config_file_cached,
				    sizeof(button_config_file_cached));
}

void button_file_register_cb(buttons_callback_t callback)
{
	low_level_event_cb = callback;
}

void button_file_set_measure_state(bool enable)
{
	button_file_transmit_state = enable;
	button_config_file_transmit_state = enable;
}

void button_file_set_test_mode(bool enable)
{
	if (test_mode_state == enable) {
		return;
	}

	test_mode_state = enable;
	if (enable) {
		button_config_file_cached.transmit_mask_0 = true;
		button_config_file_cached.transmit_mask_1 = true;
		button_config_file_cached.enabled = true;
	} else {
		read_config();
	}
}

bool button_file_is_enabled(void)
{
	return button_config_file_cached.enabled != 0U;
}

void button_file_set_enabled(bool enable)
{
	if ((button_config_file_cached.enabled != 0U) != enable) {
		button_config_file_cached.enabled = enable;
		(void)d7_file_write(BUTTON_CONFIG_FILE_ID, &button_config_file_cached,
				    sizeof(button_config_file_cached));
	}
}
