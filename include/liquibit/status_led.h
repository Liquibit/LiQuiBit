/*
 * Copyright (c) 2026 LiQuiBit
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/**
 * @file
 * @brief Status LED of the LiQuiBit boards, the led0 devicetree alias.
 */

#ifndef LIQUIBIT_STATUS_LED_H_
#define LIQUIBIT_STATUS_LED_H_

#include <stdint.h>

/**
 * @brief Flash the status LED.
 *
 * The LED is on for 100 ms per flash, with 200 ms between flashes. The call
 * returns immediately. It is ignored while a previous sequence is running.
 * This function can be called from any thread.
 *
 * @param count Number of flashes.
 */
void status_led_flash(uint8_t count);

#endif /* LIQUIBIT_STATUS_LED_H_ */
