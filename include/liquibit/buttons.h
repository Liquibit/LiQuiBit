/*
 * Copyright (c) 2026 LiQuiBit
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/**
 * @file
 * @brief Push buttons of the LiQuiBit boards.
 *
 * The buttons are the sw0 to sw2 devicetree aliases, which must be gpio-keys
 * nodes. Their events are delivered by the input subsystem and forwarded to
 * the Sub-IoT scheduler thread.
 */

#ifndef LIQUIBIT_BUTTONS_H_
#define LIQUIBIT_BUTTONS_H_

#include <stdbool.h>
#include <stdint.h>

/** Maximum number of buttons */
#define BUTTONS_MAX 3

/** Combinations of pressed buttons, bit n is set when button n + 1 is pressed */
enum buttons_state {
	NO_BUTTON_PRESSED = 0,
	BUTTON1_PRESSED = 1,
	BUTTON2_PRESSED = 2,
	BUTTON1_2_PRESSED = 3,
	BUTTON3_PRESSED = 4,
	BUTTON1_3_PRESSED = 5,
	BUTTON2_3_PRESSED = 6,
	ALL_BUTTONS_PRESSED = 7,
};

/**
 * @brief Button event callback, called from the Sub-IoT scheduler thread.
 *
 * @param button_id Index of the button that changed, 0 for sw0.
 * @param pressed True when the button got pressed, false when released.
 * @param buttons_state Bitmask of the pressed buttons, see enum buttons_state.
 */
typedef void (*buttons_callback_t)(uint8_t button_id, bool pressed, uint8_t buttons_state);

/**
 * @brief Initialize the buttons and register the event callback.
 *
 * Also samples the state of the buttons, see buttons_get_booted_state().
 * Must be called from the Sub-IoT scheduler thread.
 *
 * @param callback Function called for every button event.
 *
 * @return 0 on success, a negative error code otherwise.
 */
int buttons_init(buttons_callback_t callback);

/**
 * @brief Get the buttons that were pressed when buttons_init() was called.
 *
 * @return Bitmask of the pressed buttons, see enum buttons_state.
 */
uint8_t buttons_get_booted_state(void);

#endif /* LIQUIBIT_BUTTONS_H_ */
