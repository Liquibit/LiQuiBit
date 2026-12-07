/*
 * Copyright (c) 2026 LiQuiBit
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <errno.h>
#include <string.h>

#include <zephyr/logging/log.h>
#include <zephyr/sys/util.h>
#include <zephyr/toolchain.h>

#include <liquibit/d7_file.h>

#include "d7ap_fs.h"

LOG_MODULE_REGISTER(liquibit, CONFIG_LIQUIBIT_LOG_LEVEL);

/* The files are transmitted as raw little-endian structures */
BUILD_ASSERT(IS_ENABLED(CONFIG_LITTLE_ENDIAN), "Little-endian CPU required");

int d7_file_init_config(uint8_t file_id, void *config, uint32_t size)
{
	const d7ap_fs_file_header_t header = {
		.file_permissions = {
			.guest_read = true,
			.guest_write = true,
			.user_read = true,
			.user_write = true,
		},
		.file_properties.storage_class = FS_STORAGE_PERMANENT,
		.length = size,
		.allocated_length = size + D7_FILE_CONFIG_SPARE,
	};
	uint8_t stored[D7_FILE_SIZE_MAX];
	uint32_t length = size;
	int ret;

	if (size > sizeof(stored)) {
		return -EINVAL;
	}

	/* The defaults in config are kept for the bytes that cannot be read */
	ret = d7ap_fs_read_file(file_id, 0, stored, &length, ROOT_AUTH);
	if (ret == 0) {
		memcpy(config, stored, MIN(length, size));
	} else if (ret == -ENOENT) {
		ret = d7ap_fs_init_file(file_id, &header, config);
		if (ret != 0) {
			LOG_ERR("Cannot create configuration file %u (%d)", file_id, ret);
		}
	} else {
		LOG_ERR("Cannot read configuration file %u (%d), using the defaults", file_id,
			ret);
	}

	return ret;
}

int d7_file_init_data(uint8_t file_id, uint32_t size)
{
	static const uint8_t zeros[D7_FILE_SIZE_MAX];
	const d7ap_fs_file_header_t header = {
		.file_permissions = {
			.guest_read = true,
			.user_read = true,
		},
		.file_properties.storage_class = FS_STORAGE_VOLATILE,
		.length = size,
		.allocated_length = size,
	};
	int ret;

	if (size > sizeof(zeros)) {
		return -EINVAL;
	}

	ret = d7ap_fs_init_file(file_id, &header, zeros);
	if (ret != 0) {
		LOG_ERR("Cannot create data file %u (%d)", file_id, ret);
	}

	return ret;
}

int d7_file_read(uint8_t file_id, void *data, uint32_t size)
{
	uint32_t length = size;
	int ret;

	ret = d7ap_fs_read_file(file_id, 0, data, &length, ROOT_AUTH);
	if (ret != 0) {
		LOG_ERR("Cannot read file %u (%d)", file_id, ret);
	}

	return ret;
}

int d7_file_write(uint8_t file_id, const void *data, uint32_t size)
{
	int ret;

	ret = d7ap_fs_write_file(file_id, 0, data, size, ROOT_AUTH);
	if (ret != 0) {
		LOG_ERR("Cannot write file %u (%d)", file_id, ret);
	}

	return ret;
}
