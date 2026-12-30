/*
 * Copyright (c) 2026 LiQuiBit
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/* Motion events of the passive infrared detector */

#include <zephyr/logging/log.h>
#include <zephyr/toolchain.h>

#include <liquibit/d7_file.h>
#include <liquibit/little_queue.h>

#include "d7ap_fs.h"
#include "pyd1598.h"
#include "sensor_files.h"

LOG_MODULE_DECLARE(push7_button, LOG_LEVEL_INF);

struct pir_file {
	uint8_t mask;
} __packed;

struct pir_config_file {
	uint8_t transmit_mask_0;
	uint8_t transmit_mask_1;
	uint8_t filter_source;  /* 0: band-pass filtered PIR signal */
	uint8_t window_time;    /* 2 s + window_time * 2 s */
	uint8_t pulse_counter;  /* pulse_counter + 1 pulses */
	uint16_t blind_time;    /* seconds */
	uint8_t threshold;
	uint8_t enabled;
} __packed;

BUILD_ASSERT(sizeof(struct pir_file) == 1);
BUILD_ASSERT(sizeof(struct pir_config_file) == 9);

static struct pir_config_file pir_config_file_cached = {
	.transmit_mask_0 = true,
	.transmit_mask_1 = true,
	.filter_source = 0,
	.window_time = 1,
	.pulse_counter = 1,
	.blind_time = 14,
	.threshold = 0x18,
	.enabled = false,
};

static bool pir_file_transmit_state;
static bool pir_config_file_transmit_state;
static bool test_mode_state;

static void read_config(void)
{
	(void)d7_file_read(PIR_CONFIG_FILE_ID, &pir_config_file_cached,
			   sizeof(pir_config_file_cached));
}

static void queue_config(void)
{
	(void)little_queue_add_file(PIR_CONFIG_FILE_ID, (const uint8_t *)&pir_config_file_cached,
				    sizeof(pir_config_file_cached));
}

static void apply_settings(void)
{
	pyd1598_set_settings(pir_config_file_cached.filter_source,
			     pir_config_file_cached.window_time,
			     pir_config_file_cached.pulse_counter, pir_config_file_cached.blind_time,
			     pir_config_file_cached.threshold);
}

static void motion_callback(bool motion)
{
	const struct pir_file pir_file = {
		.mask = motion ? 1U : 0U,
	};

	(void)d7_file_write(PIR_FILE_ID, &pir_file, sizeof(pir_file));
}

static void file_modified_callback(uint8_t file_id)
{
	if (file_id == PIR_CONFIG_FILE_ID) {
		read_config();
		apply_settings();
		pyd1598_set_state((pir_config_file_cached.enabled != 0U) && pir_file_transmit_state);

		if (pir_config_file_transmit_state) {
			queue_config();
		}
	} else if (file_id == PIR_FILE_ID) {
		struct pir_file pir_file;
		bool transmit;

		if (d7_file_read(PIR_FILE_ID, &pir_file, sizeof(pir_file)) != 0) {
			return;
		}

		transmit = (pir_file.mask != 0U) ? (pir_config_file_cached.transmit_mask_1 != 0U)
						 : (pir_config_file_cached.transmit_mask_0 != 0U);
		if (transmit) {
			(void)little_queue_add_file(PIR_FILE_ID, (const uint8_t *)&pir_file,
						    sizeof(pir_file));
		}
	}
}

int pir_files_initialize(void)
{
	int ret;

	/* File errors are logged: carry on with the default configuration */
	(void)d7_file_init_config(PIR_CONFIG_FILE_ID, &pir_config_file_cached,
				  sizeof(pir_config_file_cached));
	(void)d7_file_init_data(PIR_FILE_ID, sizeof(struct pir_file));

	(void)d7ap_fs_register_file_modified_callback(PIR_CONFIG_FILE_ID, &file_modified_callback);
	(void)d7ap_fs_register_file_modified_callback(PIR_FILE_ID, &file_modified_callback);

	/* The detector starts disabled */
	ret = pyd1598_init(&motion_callback);
	if (ret != 0) {
		LOG_WRN("No motion detector (%d)", ret);
		return 0;
	}

	apply_settings();

	return 0;
}

void pir_file_transmit_config_file(void)
{
	read_config();
	queue_config();
}

void pir_file_set_measure_state(bool enable)
{
	if (pir_file_transmit_state != enable) {
		pir_file_transmit_state = enable;
		pyd1598_set_state(enable && (pir_config_file_cached.enabled != 0U));
	}
}

void pir_file_set_test_mode(bool enable)
{
	/* Test mode transmits every event, whatever the configuration */
	if (test_mode_state == enable) {
		return;
	}

	test_mode_state = enable;
	if (enable) {
		pir_config_file_cached.transmit_mask_0 = true;
		pir_config_file_cached.transmit_mask_1 = true;
		pir_config_file_cached.enabled = true;
		pyd1598_set_state(true);
	} else {
		read_config();
		pyd1598_set_state((pir_config_file_cached.enabled != 0U) && pir_file_transmit_state);
	}
}

bool pir_file_is_enabled(void)
{
	return pir_config_file_cached.enabled != 0U;
}

void pir_file_set_enabled(bool enable)
{
	if ((pir_config_file_cached.enabled != 0U) != enable) {
		pir_config_file_cached.enabled = enable;
		(void)d7_file_write(PIR_CONFIG_FILE_ID, &pir_config_file_cached,
				    sizeof(pir_config_file_cached));
	}
}
