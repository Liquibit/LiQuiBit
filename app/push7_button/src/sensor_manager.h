/*
 * Copyright (c) 2026 LiQuiBit
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * Control of all sensor files of the PUSH7. All functions must be called from
 * the Sub-IoT scheduler thread.
 */

#ifndef PUSH7_SENSOR_MANAGER_H_
#define PUSH7_SENSOR_MANAGER_H_

#include <stdbool.h>
#include <stdint.h>

#include <liquibit/buttons.h>

/*
 * Settings toggled in the sensor configuration state, indexed by the button
 * combination that selects them.
 */
enum sensor_array_index {
	HUMIDITY_SENSOR_INDEX = BUTTON1_PRESSED,
	LIGHT_SENSOR_INDEX = BUTTON2_PRESSED,
	PIR_SENSOR_INDEX = BUTTON3_PRESSED,
	HALL_EFFECT_SENSOR_INDEX = BUTTON1_2_PRESSED,
	BUTTON_SENSOR_INDEX = BUTTON1_3_PRESSED,
	QUEUE_LIGHT_STATE = BUTTON2_3_PRESSED,
	HIGH_TX_POWER_STATE = ALL_BUTTONS_PRESSED,
	SENSOR_ARRAY_SIZE,
};

void sensor_manager_init(void);
void sensor_manager_set_transmit_state(bool state);
void sensor_manager_set_test_mode(bool enable);
void sensor_manager_set_sensor_states(const bool states[SENSOR_ARRAY_SIZE]);
void sensor_manager_get_sensor_states(bool states[SENSOR_ARRAY_SIZE]);
void sensor_manager_set_interval(uint32_t interval);
void sensor_manager_measure_sensor(uint8_t sensor);
void sensor_manager_send_config_files(void);
void sensor_manager_set_light_threshold(bool high_threshold);
bool sensor_manager_get_light_detection_state(void);
void sensor_manager_set_light_detection_state(bool state);

#endif /* PUSH7_SENSOR_MANAGER_H_ */
