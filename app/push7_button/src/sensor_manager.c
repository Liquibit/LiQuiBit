/*
 * Copyright (c) 2026 LiQuiBit
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <zephyr/logging/log.h>

#include <liquibit/button_file.h>
#include <liquibit/device_state_file.h>

#include "sensor_files.h"
#include "sensor_manager.h"

LOG_MODULE_DECLARE(push7_button, LOG_LEVEL_INF);

static bool current_transmit_state;
static bool current_testmode_state;

void sensor_manager_init(void)
{
	/* Battery voltage and versions, queue LED and transmission power */
	(void)device_state_files_initialize();
	(void)pir_files_initialize();
	(void)light_files_initialize();
	(void)humidity_files_initialize();
	(void)hall_effect_files_initialize();
	(void)button_files_initialize();
}

void sensor_manager_set_transmit_state(bool state)
{
	if (state == current_transmit_state) {
		return;
	}

	humidity_file_set_measure_state(state);
	device_state_file_set_measure_state(state);
	pir_file_set_measure_state(state);
	light_file_set_measure_state(state);
	hall_effect_file_set_measure_state(state);
	button_file_set_measure_state(state);

	current_transmit_state = state;
}

void sensor_manager_set_test_mode(bool enable)
{
	if (enable == current_testmode_state) {
		return;
	}

	/* Short measurement intervals, and transmission of every event */
	LOG_INF("Test mode %s", enable ? "enabled" : "disabled");
	humidity_file_set_test_mode(enable);
	device_state_file_set_test_mode(enable);
	pir_file_set_test_mode(enable);
	light_file_set_test_mode(enable);
	hall_effect_file_set_test_mode(enable);
	button_file_set_test_mode(enable);

	current_testmode_state = enable;
}

void sensor_manager_set_sensor_states(const bool states[SENSOR_ARRAY_SIZE])
{
	humidity_file_set_enabled(states[HUMIDITY_SENSOR_INDEX]);
	light_file_set_enabled(states[LIGHT_SENSOR_INDEX]);
	pir_file_set_enabled(states[PIR_SENSOR_INDEX]);
	hall_effect_file_set_enabled(states[HALL_EFFECT_SENSOR_INDEX]);
	button_file_set_enabled(states[BUTTON_SENSOR_INDEX]);
	device_state_file_set_led_enabled(states[QUEUE_LIGHT_STATE]);
	device_state_file_set_high_tx_power_state(states[HIGH_TX_POWER_STATE]);

	LOG_INF("Set humidity %d, light %d, PIR %d, hall effect %d, button %d, queue LED %d, "
		"high power %d",
		states[HUMIDITY_SENSOR_INDEX], states[LIGHT_SENSOR_INDEX], states[PIR_SENSOR_INDEX],
		states[HALL_EFFECT_SENSOR_INDEX], states[BUTTON_SENSOR_INDEX],
		states[QUEUE_LIGHT_STATE], states[HIGH_TX_POWER_STATE]);
}

void sensor_manager_get_sensor_states(bool states[SENSOR_ARRAY_SIZE])
{
	states[NO_BUTTON_PRESSED] = false;
	states[HUMIDITY_SENSOR_INDEX] = humidity_file_is_enabled();
	states[LIGHT_SENSOR_INDEX] = light_file_is_enabled();
	states[PIR_SENSOR_INDEX] = pir_file_is_enabled();
	states[HALL_EFFECT_SENSOR_INDEX] = hall_effect_file_is_enabled();
	states[BUTTON_SENSOR_INDEX] = button_file_is_enabled();
	states[QUEUE_LIGHT_STATE] = device_state_file_is_led_enabled();
	states[HIGH_TX_POWER_STATE] = device_state_file_get_high_tx_power_state();
}

void sensor_manager_set_interval(uint32_t interval)
{
	/* Only the periodic sensors have an interval */
	humidity_file_set_interval(interval);
	light_file_set_interval(interval);
	LOG_INF("Sensor interval %u s", interval);
}

void sensor_manager_measure_sensor(uint8_t sensor)
{
	/* Manual measurement, in test state */
	switch (sensor) {
	case 0:
		humidity_file_execute_measurement();
		break;
	case 1:
		light_file_execute_measurement();
		break;
	case 2:
		device_state_file_execute_measurement();
		break;
	default:
		break;
	}
}

void sensor_manager_send_config_files(void)
{
	device_state_file_transmit_config_file();
	humidity_file_transmit_config_file();
	light_file_transmit_config_file();
	pir_file_transmit_config_file();
	hall_effect_file_transmit_config_file();
}

void sensor_manager_set_light_threshold(bool high_threshold)
{
	light_file_set_current_light_as_threshold(high_threshold);
}

bool sensor_manager_get_light_detection_state(void)
{
	return light_file_get_light_detection_mode();
}

void sensor_manager_set_light_detection_state(bool state)
{
	light_file_set_light_detection_mode(state);
}
