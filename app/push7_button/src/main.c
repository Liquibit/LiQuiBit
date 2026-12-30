/*
 * Copyright (c) 2026 LiQuiBit
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * PUSH7 button application: a DASH7 sensor node with buttons, humidity,
 * temperature, light, motion and hall effect sensors. The buttons held at
 * boot select the application state:
 *
 * - none: operational, sensors measure and transmit
 * - button 1: sensor configuration, enable or disable sensors
 * - button 2: interval configuration of the periodic sensors
 * - button 3: sleep, nothing is measured nor transmitted
 * - buttons 2 and 3: test, operational with manual measurements
 * - buttons 1 and 3: light detection configuration
 */

#include <stdbool.h>
#include <stdint.h>

#include <zephyr/logging/log.h>

#include <liquibit/button_file.h>
#include <liquibit/buttons.h>
#include <liquibit/little_queue.h>
#include <liquibit/state_machine_file.h>
#include <liquibit/status_led.h>

#include "bootstrap.h"
#include "hwsystem.h"
#include "scheduler.h"
#include "sensor_manager.h"
#include "timer.h"

LOG_MODULE_REGISTER(push7_button, LOG_LEVEL_INF);

/* Interval increments of the interval configuration state, in seconds */
#define INTERVAL_STEP_BUTTON1 30
#define INTERVAL_STEP_BUTTON2 (10 * 60)
#define INTERVAL_STEP_BUTTON3 (2 * 60 * 60)

/*
 * Time without buttons after which a configuration state ends. The supply can also drop while a
 * button is pressed: the device then starts in such a state, in which it does not send.
 */
#define CONFIGURATION_TIMEOUT (10 * 60 * TIMER_TICKS_PER_SEC)

enum input_type {
	BUTTON1_EVENT = 0,
	BUTTON2_EVENT = 1,
	BUTTON3_EVENT = 2,
	HALL_EFFECT_EVENT,
	STATE_COUNTER_EVENT,
};

static uint8_t current_app_state = BOOTED_STATE;
static uint8_t previous_app_state = BOOTED_STATE;
static uint8_t current_buttons_state = NO_BUTTON_PRESSED;
static uint8_t max_buttons_state = NO_BUTTON_PRESSED;
static uint8_t prev_max_buttons_state = NO_BUTTON_PRESSED;
static uint8_t prev_input_type = STATE_COUNTER_EVENT;
static bool sensor_enabled_state_array[SENSOR_ARRAY_SIZE];
static uint32_t new_sensor_interval;

static void leave_configuration_task(void *arg);

/* (Re)start the time after which a configuration state ends */
static void start_configuration_timeout(void)
{
	timer_cancel_task(&leave_configuration_task);
	(void)timer_post_task_delay(&leave_configuration_task, CONFIGURATION_TIMEOUT);
}

static void switch_state(uint8_t new_state)
{
	LOG_INF("Entering state %u", new_state);
	current_app_state = new_state;

	previous_app_state = state_machine_file_switch_state(current_app_state);

	/* Only measure and transmit in the operational and test states */
	sensor_manager_set_transmit_state((new_state == OPERATIONAL_STATE) ||
					  (new_state == TEST_STATE));

	switch (new_state) {
	case OPERATIONAL_STATE:
		/* Report the configuration after a configuration or sleep state */
		if ((previous_app_state != BOOTED_STATE) &&
		    (previous_app_state != OPERATIONAL_STATE) &&
		    (previous_app_state != TEST_STATE)) {
			sensor_manager_send_config_files();
		}
		break;
	case SENSOR_CONFIGURATION_STATE:
		sensor_manager_get_sensor_states(sensor_enabled_state_array);
		start_configuration_timeout();
		break;
	case INTERVAL_CONFIGURATION_STATE:
		new_sensor_interval = 0U;
		start_configuration_timeout();
		break;
	case LIGHT_DETECTION_CONFIGURATION_STATE:
		start_configuration_timeout();
		break;
	default:
		break;
	}
}

static void leave_configuration_task(void *arg)
{
	ARG_UNUSED(arg);

	switch_state(OPERATIONAL_STATE);
}

/* One flash if the setting is enabled, two if disabled */
static void display_state(bool state)
{
	status_led_flash(state ? 1 : 2);
}

/*
 * Each button combination selects a setting. The first press of a
 * combination shows the setting, the next presses toggle it. The setting is
 * applied when all buttons are released.
 */
static void sensor_configuration_input_event_handler(uint8_t input)
{
	if ((input == STATE_COUNTER_EVENT) || (input == HALL_EFFECT_EVENT)) {
		return;
	}

	if (current_buttons_state == NO_BUTTON_PRESSED) {
		if (max_buttons_state == NO_BUTTON_PRESSED) {
			return;
		}

		if (max_buttons_state == prev_max_buttons_state) {
			sensor_enabled_state_array[max_buttons_state] =
				!sensor_enabled_state_array[max_buttons_state];
			sensor_manager_set_sensor_states(sensor_enabled_state_array);
		}

		display_state(sensor_enabled_state_array[max_buttons_state]);
		prev_max_buttons_state = max_buttons_state;
		max_buttons_state = NO_BUTTON_PRESSED;
	} else if (current_buttons_state > max_buttons_state) {
		/* Keep the largest combination of buttons pressed together */
		max_buttons_state = current_buttons_state;
	}
}

/* Each button release increases the interval of the periodic sensors */
static void interval_configuration_input_event_handler(uint8_t input, bool pressed)
{
	if ((current_buttons_state != NO_BUTTON_PRESSED) || pressed) {
		return;
	}

	switch (input) {
	case BUTTON1_EVENT:
		new_sensor_interval += INTERVAL_STEP_BUTTON1;
		sensor_manager_set_interval(new_sensor_interval);
		status_led_flash(1);
		break;
	case BUTTON2_EVENT:
		new_sensor_interval += INTERVAL_STEP_BUTTON2;
		sensor_manager_set_interval(new_sensor_interval);
		status_led_flash(2);
		break;
	case BUTTON3_EVENT:
		new_sensor_interval += INTERVAL_STEP_BUTTON3;
		sensor_manager_set_interval(new_sensor_interval);
		status_led_flash(3);
		break;
	default:
		break;
	}
}

/*
 * Button 1 measures the humidity, button 2 the light and button 3 the
 * battery voltage.
 */
static void test_state_input_event_handler(uint8_t input, bool pressed)
{
	if ((current_buttons_state != NO_BUTTON_PRESSED) || pressed) {
		return;
	}

	sensor_manager_measure_sensor(input);
}

/*
 * Button 1 shows, then toggles the light detection. Buttons 2 and 3 set the
 * high and low thresholds from the current light level.
 */
static void light_detection_configuration_input_event_handler(uint8_t input, bool pressed)
{
	if ((current_buttons_state != NO_BUTTON_PRESSED) || pressed) {
		return;
	}

	switch (input) {
	case BUTTON1_EVENT:
		if (prev_input_type == BUTTON1_EVENT) {
			sensor_manager_set_light_detection_state(
				!sensor_manager_get_light_detection_state());
		}
		display_state(sensor_manager_get_light_detection_state());
		break;
	case BUTTON2_EVENT:
		sensor_manager_set_light_threshold(true);
		break;
	case BUTTON3_EVENT:
		sensor_manager_set_light_threshold(false);
		break;
	default:
		break;
	}

	prev_input_type = input;
}

static void userbutton_callback(uint8_t button_id, bool pressed, uint8_t buttons_state)
{
	current_buttons_state = buttons_state;

	switch (current_app_state) {
	case SENSOR_CONFIGURATION_STATE:
		start_configuration_timeout();
		sensor_configuration_input_event_handler(button_id);
		break;
	case INTERVAL_CONFIGURATION_STATE:
		start_configuration_timeout();
		interval_configuration_input_event_handler(button_id, pressed);
		break;
	case TEST_STATE:
		test_state_input_event_handler(button_id, pressed);
		break;
	case LIGHT_DETECTION_CONFIGURATION_STATE:
		start_configuration_timeout();
		light_detection_configuration_input_event_handler(button_id, pressed);
		break;
	default:
		/* The buttons only generate events in the operational state */
		break;
	}
}

/* Called on the Sub-IoT work queue once the storage of the file system is ready */
void bootstrap(void *arg)
{
	uint8_t booted_button_state = 0U;
	system_reboot_reason_t reason = hw_system_reboot_reason();

	ARG_UNUSED(arg);

	(void)sched_register_task(&leave_configuration_task);
	little_queue_init();
	button_file_register_cb(&userbutton_callback);
	(void)state_machine_file_initialize();
	sensor_manager_init();

	/*
	 * The buttons held at boot select the state, when it is the user who started the device. A
	 * device which restarted by itself must not stop sending because of a button.
	 */
	if ((reason == REBOOT_REASON_POR) || (reason == REBOOT_REASON_RESET_PIN)) {
		booted_button_state = buttons_get_booted_state();
	}
	switch (booted_button_state) {
	case BUTTON1_PRESSED:
		switch_state(SENSOR_CONFIGURATION_STATE);
		break;
	case BUTTON2_PRESSED:
		switch_state(INTERVAL_CONFIGURATION_STATE);
		break;
	case BUTTON3_PRESSED:
		switch_state(SLEEP_STATE);
		break;
	case BUTTON2_3_PRESSED:
		switch_state(TEST_STATE);
		break;
	case BUTTON1_3_PRESSED:
		switch_state(LIGHT_DETECTION_CONFIGURATION_STATE);
		break;
	default:
		switch_state(OPERATIONAL_STATE);
		break;
	}

	status_led_flash(current_app_state);

	LOG_INF("PUSH7 booted, buttons %u", booted_button_state);
}
