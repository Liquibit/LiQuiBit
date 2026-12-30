/*
 * Copyright (c) 2026 LiQuiBit
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * SENSE7 basic application: transmits periodically the pressure, the
 * temperature and the battery voltage to the DASH7 gateways.
 */

#include <stdbool.h>
#include <stdint.h>

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include <liquibit/device_state_file.h>
#include <liquibit/little_queue.h>
#include <liquibit/sensor_work.h>
#include <liquibit/state_machine_file.h>
#include <liquibit/status_led.h>

#include "bootstrap.h"
#include "pressure_file.h"
#include "sensors.h"

LOG_MODULE_REGISTER(sense7_basic, LOG_LEVEL_INF);

static void sleep_handler(struct k_work *work)
{
	ARG_UNUSED(work);

	sensors_sleep_unused();
}

static K_WORK_DEFINE(sleep_work, sleep_handler);

static void switch_state(uint8_t new_state)
{
	bool operational = (new_state == OPERATIONAL_STATE);

	LOG_INF("Entering state %u", new_state);
	(void)state_machine_file_switch_state(new_state);

	/* Only measure and transmit in the operational state */
	pressure_file_set_measure_state(operational);
	device_state_file_set_measure_state(operational);
}

/* Called on the Sub-IoT work queue once the storage of the file system is ready */
void bootstrap(void *arg)
{
	ARG_UNUSED(arg);

	little_queue_init();
	(void)state_machine_file_initialize();
	/* Battery voltage and versions */
	(void)device_state_files_initialize();
	(void)pressure_files_initialize();
	(void)sensor_work_submit(&sleep_work);

	status_led_flash(1);
	switch_state(OPERATIONAL_STATE);

	LOG_INF("SENSE7 booted");
}
