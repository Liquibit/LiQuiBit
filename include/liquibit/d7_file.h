/*
 * Copyright (c) 2026 LiQuiBit
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/**
 * @file
 * @brief Helpers for the D7A files of the LiQuiBit applications.
 *
 * Every sensor of an application has a volatile data file, transmitted when
 * it is written, and a permanent configuration file that can be changed over
 * the air. The content of the files is packed and little-endian. These
 * functions must be called from the Sub-IoT scheduler thread.
 */

#ifndef LIQUIBIT_D7_FILE_H_
#define LIQUIBIT_D7_FILE_H_

#include <stdint.h>

#include "timer.h"

/** Number of spare bytes allocated to configuration files */
#define D7_FILE_CONFIG_SPARE 10

/** Maximum size of a data or configuration file */
#define D7_FILE_SIZE_MAX 16

/**
 * @brief Initialize a permanent configuration file.
 *
 * Reads the file into @p config if it exists. Otherwise, creates it with the
 * content of @p config as default value. If the file cannot be read,
 * @p config keeps its default value: the error is logged and callers carry
 * on with the defaults.
 *
 * @param file_id File identifier.
 * @param config Default content, replaced by the stored content.
 * @param size Size of the file content, at most @ref D7_FILE_SIZE_MAX.
 *
 * @return 0 on success, a negative error code otherwise.
 */
int d7_file_init_config(uint8_t file_id, void *config, uint32_t size);

/**
 * @brief Create a volatile data file, filled with zeros.
 *
 * @param file_id File identifier.
 * @param size Size of the file content, at most @ref D7_FILE_SIZE_MAX.
 *
 * @return 0 on success, a negative error code otherwise.
 */
int d7_file_init_data(uint8_t file_id, uint32_t size);

/**
 * @brief Read the content of a file.
 *
 * @param file_id File identifier.
 * @param data Buffer for the content.
 * @param size Number of bytes to read.
 *
 * @return 0 on success, a negative error code otherwise.
 */
int d7_file_read(uint8_t file_id, void *data, uint32_t size);

/**
 * @brief Write the content of a file, which runs its modified callback.
 *
 * @param file_id File identifier.
 * @param data New content.
 * @param size Number of bytes to write.
 *
 * @return 0 on success, a negative error code otherwise.
 */
int d7_file_write(uint8_t file_id, const void *data, uint32_t size);

/**
 * @brief Convert a measurement interval to Sub-IoT timer ticks.
 *
 * @param seconds Interval in seconds.
 *
 * @return Number of ticks, saturated to the largest timer delay. The timer compares signed
 *         differences: a longer delay is in the past, and expires at once.
 */
static inline timer_tick_t d7_file_interval_ticks(uint32_t seconds)
{
	if (seconds > (INT32_MAX / TIMER_TICKS_PER_SEC)) {
		return INT32_MAX;
	}

	return seconds * TIMER_TICKS_PER_SEC;
}

#endif /* LIQUIBIT_D7_FILE_H_ */
