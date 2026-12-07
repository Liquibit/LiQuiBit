/*
 * Copyright (c) 2026 LiQuiBit
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/**
 * @file
 * @brief Application state machine file (ID 79).
 *
 * The permanent file holds the current and previous application state.
 * These functions must be called from the Sub-IoT scheduler thread.
 */

#ifndef LIQUIBIT_STATE_MACHINE_FILE_H_
#define LIQUIBIT_STATE_MACHINE_FILE_H_

#include <stdint.h>

/** Identifier of the state machine file */
#define STATE_MACHINE_FILE_ID 79

/** Application states */
enum app_state {
	BOOTED_STATE = 0,
	OPERATIONAL_STATE = 1,
	SENSOR_CONFIGURATION_STATE = 2,
	INTERVAL_CONFIGURATION_STATE = 3,
	TEST_STATE = 4,
	SLEEP_STATE = 5,
	LIGHT_DETECTION_CONFIGURATION_STATE = 6,
};

/**
 * @brief Initialize the state machine file.
 *
 * @return 0 on success, a negative error code otherwise.
 */
int state_machine_file_initialize(void);

/**
 * @brief Store a new application state.
 *
 * The current state becomes the previous state.
 *
 * @param state New state, see enum app_state.
 *
 * @return The previous state.
 */
uint8_t state_machine_file_switch_state(uint8_t state);

#endif /* LIQUIBIT_STATE_MACHINE_FILE_H_ */
