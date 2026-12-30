/*
 * Copyright (c) 2026 LiQuiBit
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <zephyr/toolchain.h>

#include <liquibit/d7_file.h>
#include <liquibit/state_machine_file.h>

struct state_machine_file {
	uint8_t current_app_state;
	uint8_t previous_app_state;
} __packed;

BUILD_ASSERT(sizeof(struct state_machine_file) == 2);

static struct state_machine_file state_machine_file_cached;

int state_machine_file_initialize(void)
{
	return d7_file_init_config(STATE_MACHINE_FILE_ID, &state_machine_file_cached,
				   sizeof(state_machine_file_cached));
}

uint8_t state_machine_file_switch_state(uint8_t state)
{
	state_machine_file_cached.previous_app_state = state_machine_file_cached.current_app_state;
	state_machine_file_cached.current_app_state = state;
	(void)d7_file_write(STATE_MACHINE_FILE_ID, &state_machine_file_cached,
			    sizeof(state_machine_file_cached));

	return state_machine_file_cached.previous_app_state;
}
