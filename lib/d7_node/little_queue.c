/*
 * Copyright (c) 2026 LiQuiBit
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <errno.h>

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/random/random.h>
#include <zephyr/sys/util.h>

#include <liquibit/d7_file.h>
#include <liquibit/little_queue.h>
#include <liquibit/network_manager.h>
#include <liquibit/status_led.h>

#include "fifo.h"
#include "hwsystem.h"
#include "scheduler.h"
#include "timer.h"

LOG_MODULE_DECLARE(liquibit, CONFIG_LIQUIBIT_LOG_LEVEL);

/* Delay before the next file is transmitted, in timer ticks */
#define NEXT_FILE_DELAY 50

/*
 * Range of the random delay added before a retry. Two nodes with the same period, of which the
 * messages collide, would otherwise repeat them at the same moments, and lose all of them until
 * their clocks have drifted apart.
 */
#define RETRY_DELAY_RANGE TIMER_TICKS_PER_SEC

/* Files dropped for this many seconds, and none acknowledged, restart the device */
#define FAILURE_LIMIT_S (CONFIG_LIQUIBIT_QUEUE_FAILURE_DAYS * 24U * 3600U)

/* Delay before another attempt when the ALP layer has no command free */
#define NO_COMMAND_DELAY TIMER_TICKS_PER_SEC

/* The queue keeps the file contents, and a size and identifier per file */
static uint8_t file_fifo_buffer[CONFIG_LIQUIBIT_QUEUE_BUFFER_SIZE];
static uint8_t file_info_fifo_buffer[CONFIG_LIQUIBIT_QUEUE_MAX_FILES * 2];

static fifo_t file_fifo;
static fifo_t file_info_fifo;
static uint8_t retry_counter;
/* Uptime in seconds of the first file dropped since the last acknowledged one, 0: none */
static uint32_t dropped_since;
static bool flash_led_enabled = true;

static void queue_transmit_files(void *arg)
{
	uint8_t file_buffer[D7_FILE_SIZE_MAX];
	uint8_t file_size;
	uint8_t file_id;
	int ret;

	ARG_UNUSED(arg);

	if ((fifo_get_size(&file_info_fifo) == 0U) ||
	    (network_manager_get_state() != NETWORK_MANAGER_READY)) {
		return;
	}

	(void)fifo_peek(&file_info_fifo, &file_size, 0, 1);
	(void)fifo_peek(&file_info_fifo, &file_id, 1, 1);
	(void)fifo_peek(&file_fifo, file_buffer, 0, file_size);

	LOG_DBG("Transmitting file %u, size %u", file_id, file_size);
	LOG_HEXDUMP_DBG(file_buffer, file_size, "data");

	/* Files are always sent from offset 0 */
	ret = network_manager_transmit_file(file_id, 0, file_size, file_buffer);
	if (ret != 0) {
		/* No transmission, so nothing completes and starts the next one */
		LOG_ERR("Cannot transmit file %u (%d)", file_id, ret);
		(void)timer_post_task_delay(&queue_transmit_files, NO_COMMAND_DELAY);
	}
}

static void check_failure_limit(void)
{
	uint32_t now = k_uptime_seconds();

	if (dropped_since == 0U) {
		dropped_since = MAX(now, 1U);
	} else if ((now - dropped_since) > FAILURE_LIMIT_S) {
		LOG_ERR("No acknowledgement for %u s, restarting", now - dropped_since);
		hw_reset();
	}
}

static void queue_transmit_completed(bool success)
{
	timer_tick_t delay = NEXT_FILE_DELAY;
	uint8_t file_size;
	uint8_t file_id;

	/* Remove the file once transmitted, or after too many attempts */
	if (success || (retry_counter >= CONFIG_LIQUIBIT_QUEUE_MAX_RETRIES)) {
		(void)fifo_peek(&file_info_fifo, &file_size, 0, 1);
		(void)fifo_peek(&file_info_fifo, &file_id, 1, 1);
		(void)fifo_skip(&file_fifo, file_size);
		(void)fifo_skip(&file_info_fifo, 2);
		/*
		 * Without a gateway, all attempts for each file would soon empty the battery.
		 * Retry once after a discarded file, until a file is acknowledged again.
		 */
		retry_counter = success ? 0U : MAX(CONFIG_LIQUIBIT_QUEUE_MAX_RETRIES, 1) - 1;

		if (!success) {
			LOG_ERR("File %u discarded, too many attempts", file_id);
			check_failure_limit();
		} else {
			dropped_since = 0U;
		}
	} else {
		retry_counter++;
	}

	if (fifo_get_size(&file_info_fifo) > 0U) {
		/* Transmit the next file, or retry the current one */
		if (!success) {
			delay += sys_rand32_get() % RETRY_DELAY_RANGE;
		}
		(void)timer_post_task_delay(&queue_transmit_files, delay);
	} else if (flash_led_enabled) {
		/* Show that the queue got empty */
		status_led_flash(1);
	}
}

static void start_transmission(void)
{
	if ((network_manager_get_state() == NETWORK_MANAGER_READY) &&
	    !timer_is_task_scheduled(&queue_transmit_files)) {
		(void)sched_post_task(&queue_transmit_files);
	}
}

int little_queue_add_file(uint8_t file_id, const uint8_t *data, uint8_t size)
{
	uint8_t info[2] = {size, file_id};

	if ((size == 0U) || (size > D7_FILE_SIZE_MAX)) {
		return -EINVAL;
	}

	if (((fifo_get_size(&file_fifo) + size) > sizeof(file_fifo_buffer)) ||
	    ((fifo_get_size(&file_info_fifo) + sizeof(info)) > sizeof(file_info_fifo_buffer))) {
		LOG_ERR("Queue full, file %u dropped", file_id);
		start_transmission();
		return -ENOMEM;
	}

	(void)fifo_put(&file_fifo, (uint8_t *)data, size);
	(void)fifo_put(&file_info_fifo, info, sizeof(info));
	start_transmission();

	return 0;
}

void little_queue_init(void)
{
	network_manager_init(&queue_transmit_completed);
	(void)sched_register_task(&queue_transmit_files);
	fifo_init(&file_fifo, file_fifo_buffer, sizeof(file_fifo_buffer));
	fifo_init(&file_info_fifo, file_info_fifo_buffer, sizeof(file_info_fifo_buffer));
}

void little_queue_set_led_state(bool state)
{
	flash_led_enabled = state;
}
