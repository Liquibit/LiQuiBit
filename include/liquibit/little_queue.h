/*
 * Copyright (c) 2026 LiQuiBit
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/**
 * @file
 * @brief Queue of D7AP files waiting to be transmitted.
 *
 * Files are transmitted one at a time with the network manager, in the order
 * they were queued. A file is retried a limited number of times. These
 * functions must be called from the Sub-IoT scheduler thread.
 */

#ifndef LIQUIBIT_LITTLE_QUEUE_H_
#define LIQUIBIT_LITTLE_QUEUE_H_

#include <stdbool.h>
#include <stdint.h>

/**
 * @brief Initialize the queue and the network manager.
 */
void little_queue_init(void);

/**
 * @brief Queue the content of a file for transmission.
 *
 * @param file_id File identifier.
 * @param data File content, copied into the queue.
 * @param size Size of the file content.
 *
 * @return 0 on success, -ENOMEM if the queue is full, -EINVAL if the file
 *         is too large.
 */
int little_queue_add_file(uint8_t file_id, const uint8_t *data, uint8_t size);

/**
 * @brief Enable or disable the LED flash once the queue is empty.
 *
 * @param state True to flash the status LED when all files are transmitted.
 */
void little_queue_set_led_state(bool state);

#endif /* LIQUIBIT_LITTLE_QUEUE_H_ */
