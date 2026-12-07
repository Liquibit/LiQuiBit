/*
 * Copyright (c) 2026 LiQuiBit
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * LINK7 basic application: transmits the button events and, periodically,
 * the battery voltage to the DASH7 gateways.
 */

#include <stdbool.h>
#include <stdint.h>

#include <zephyr/logging/log.h>

#include <liquibit/button_file.h>
#include <liquibit/device_state_file.h>
#include <liquibit/little_queue.h>
#include <liquibit/state_machine_file.h>
#include <liquibit/status_led.h>

#include "bootstrap.h"

LOG_MODULE_REGISTER(link7_basic, LOG_LEVEL_INF);

static uint8_t current_app_state = BOOTED_STATE;
static bool current_transmit_state;

static void sensor_manager_init(void)
{
	/* Battery voltage and versions */
	(void)device_state_files_initialize();
	/* Button events */
	(void)button_files_initialize();
}

static void sensor_manager_set_transmit_state(bool state)
{
	if (state == current_transmit_state) {
		return;
	}

	device_state_file_set_measure_state(state);
	button_file_set_measure_state(state);
	current_transmit_state = state;
}

static void switch_state(uint8_t new_state)
{
	LOG_INF("Entering state %u", new_state);
	current_app_state = new_state;

	(void)state_machine_file_switch_state(new_state);

	/* Only measure and transmit in the operational state */
	sensor_manager_set_transmit_state(new_state == OPERATIONAL_STATE);
}

static void userbutton_callback(uint8_t button_id, bool pressed, uint8_t buttons_state)
{
	/* The buttons only generate events, there is no configuration menu */
	LOG_DBG("Button %u %s, state %u, app state %u", button_id,
		pressed ? "pressed" : "released", buttons_state, current_app_state);
}

/* Called on the Sub-IoT work queue once the storage of the file system is ready */
void bootstrap(void *arg)
{
	ARG_UNUSED(arg);

	little_queue_init();
	button_file_register_cb(&userbutton_callback);
	(void)state_machine_file_initialize();
	sensor_manager_init();

	status_led_flash(1);
	switch_state(OPERATIONAL_STATE);

	LOG_INF("LINK7 booted");
}
