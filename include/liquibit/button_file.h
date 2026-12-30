/*
 * Copyright (c) 2026 LiQuiBit
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/**
 * @file
 * @brief Button data file (ID 51) and configuration file (ID 61).
 *
 * The data file holds the last button event: button index, pressed state and
 * bitmask of the pressed buttons. The configuration file selects which events
 * are transmitted. These functions must be called from the Sub-IoT scheduler
 * thread.
 */

#ifndef LIQUIBIT_BUTTON_FILE_H_
#define LIQUIBIT_BUTTON_FILE_H_

#include <stdbool.h>

#include <liquibit/buttons.h>

/** Identifier of the button data file */
#define BUTTON_FILE_ID 51

/** Identifier of the button configuration file */
#define BUTTON_CONFIG_FILE_ID 61

/**
 * @brief Initialize the button files and the buttons.
 *
 * @return 0 on success, a negative error code otherwise.
 */
int button_files_initialize(void);

/**
 * @brief Register a callback for the button events, called before the file
 *        is written. Must be called before button_files_initialize().
 *
 * @param callback Button event callback.
 */
void button_file_register_cb(buttons_callback_t callback);

/**
 * @brief Enable or disable the transmission of the button files.
 *
 * @param enable True to transmit.
 */
void button_file_set_measure_state(bool enable);

/**
 * @brief Enable or disable test mode, which transmits every button event.
 *
 * @param enable True to enable test mode.
 */
void button_file_set_test_mode(bool enable);

/**
 * @brief Check whether button events are transmitted.
 *
 * @return True if enabled in the configuration.
 */
bool button_file_is_enabled(void);

/**
 * @brief Enable or disable the transmission of button events.
 *
 * Updates the configuration file.
 *
 * @param enable True to enable.
 */
void button_file_set_enabled(bool enable);

/**
 * @brief Queue the configuration file for transmission.
 */
void button_file_transmit_config_file(void);

#endif /* LIQUIBIT_BUTTON_FILE_H_ */
