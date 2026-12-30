/*
 * Copyright (c) 2026 LiQuiBit
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/**
 * @file
 * @brief Device state data file (ID 56) and configuration file (ID 66).
 *
 * The data file holds the battery voltage and the hardware and software
 * versions. It is measured periodically. The configuration file holds the
 * measurement interval, the queue LED setting and the transmission power.
 * These functions must be called from the Sub-IoT scheduler thread.
 */

#ifndef LIQUIBIT_DEVICE_STATE_FILE_H_
#define LIQUIBIT_DEVICE_STATE_FILE_H_

#include <stdbool.h>
#include <stdint.h>

/** Identifier of the device state data file */
#define DEVICE_STATE_FILE_ID 56

/** Identifier of the device state configuration file */
#define DEVICE_STATE_CONFIG_FILE_ID 66

/**
 * @brief Initialize the device state files and the battery measurement.
 *
 * Applies the queue LED and transmission power settings.
 *
 * @return 0 on success, a negative error code otherwise.
 */
int device_state_files_initialize(void);

/**
 * @brief Enable or disable the periodic measurement and transmission.
 *
 * @param enable True to enable.
 */
void device_state_file_set_measure_state(bool enable);

/**
 * @brief Enable or disable test mode, which measures every 30 seconds.
 *
 * @param enable True to enable test mode.
 */
void device_state_file_set_test_mode(bool enable);

/**
 * @brief Check whether the periodic measurement is enabled.
 *
 * @return True if enabled in the configuration.
 */
bool device_state_file_is_enabled(void);

/**
 * @brief Enable or disable the periodic measurement in the configuration.
 *
 * @param enable True to enable.
 */
void device_state_file_set_enabled(bool enable);

/**
 * @brief Set the measurement interval in the configuration.
 *
 * @param interval Interval in seconds.
 */
void device_state_file_set_interval(uint32_t interval);

/**
 * @brief Check whether the LED flashes when the transmission queue is empty.
 *
 * @return True if enabled in the configuration.
 */
bool device_state_file_is_led_enabled(void);

/**
 * @brief Enable or disable the LED flash when the transmission queue is empty.
 *
 * @param state True to enable.
 */
void device_state_file_set_led_enabled(bool state);

/**
 * @brief Measure the battery voltage and write the data file.
 *
 * The measurement completes asynchronously.
 */
void device_state_file_execute_measurement(void);

/**
 * @brief Queue the configuration file for transmission.
 */
void device_state_file_transmit_config_file(void);

/**
 * @brief Select the high (17 dBm) or low (15 dBm) transmission power.
 *
 * @param enable_high_tx_power True for the high power.
 */
void device_state_file_set_high_tx_power_state(bool enable_high_tx_power);

/**
 * @brief Check whether the high transmission power is selected.
 *
 * @return True for the high power.
 */
bool device_state_file_get_high_tx_power_state(void);

#endif /* LIQUIBIT_DEVICE_STATE_FILE_H_ */
