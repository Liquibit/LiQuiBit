/*
 * Copyright (c) 2026 LiQuiBit
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * D7AP files of the PUSH7 sensors. Every sensor has a volatile data file and
 * a permanent configuration file:
 *
 * - humidity and temperature: files 53 and 63
 * - light: files 57 and 67
 * - passive infrared motion detector: files 58 and 68
 * - hall effect switch: files 59 and 69
 *
 * All functions must be called from the Sub-IoT scheduler thread.
 */

#ifndef PUSH7_SENSOR_FILES_H_
#define PUSH7_SENSOR_FILES_H_

#include <stdbool.h>
#include <stdint.h>

#define HUMIDITY_FILE_ID           53
#define HUMIDITY_CONFIG_FILE_ID    63
#define LIGHT_FILE_ID              57
#define LIGHT_CONFIG_FILE_ID       67
#define PIR_FILE_ID                58
#define PIR_CONFIG_FILE_ID         68
#define HALL_EFFECT_FILE_ID        59
#define HALL_EFFECT_CONFIG_FILE_ID 69

int humidity_files_initialize(void);
void humidity_file_set_measure_state(bool enable);
void humidity_file_set_test_mode(bool enable);
bool humidity_file_is_enabled(void);
void humidity_file_set_enabled(bool enable);
void humidity_file_set_interval(uint32_t interval);
void humidity_file_execute_measurement(void);
void humidity_file_transmit_config_file(void);

int light_files_initialize(void);
void light_file_set_measure_state(bool enable);
void light_file_set_test_mode(bool enable);
bool light_file_is_enabled(void);
void light_file_set_enabled(bool enable);
void light_file_set_interval(uint32_t interval);
void light_file_execute_measurement(void);
void light_file_transmit_config_file(void);
void light_file_set_light_detection_mode(bool state);
bool light_file_get_light_detection_mode(void);
void light_file_set_current_light_as_threshold(bool high_threshold);

int pir_files_initialize(void);
void pir_file_set_measure_state(bool enable);
void pir_file_set_test_mode(bool enable);
bool pir_file_is_enabled(void);
void pir_file_set_enabled(bool enable);
void pir_file_transmit_config_file(void);

int hall_effect_files_initialize(void);
void hall_effect_file_set_measure_state(bool enable);
void hall_effect_file_set_test_mode(bool enable);
bool hall_effect_file_is_enabled(void);
void hall_effect_file_set_enabled(bool enable);
void hall_effect_file_transmit_config_file(void);

#endif /* PUSH7_SENSOR_FILES_H_ */
