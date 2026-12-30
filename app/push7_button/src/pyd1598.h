/*
 * Copyright (c) 2026 LiQuiBit
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * Excelitas PYD 1598 passive infrared motion detector in wake-up mode, on the
 * excelitas,pyd1598 devicetree node. All functions must be called from the
 * Sub-IoT scheduler thread.
 */

#ifndef PUSH7_PYD1598_H_
#define PUSH7_PYD1598_H_

#include <stdbool.h>
#include <stdint.h>

/**
 * @brief Motion callback, called from the Sub-IoT scheduler thread.
 *
 * @param motion True when motion is detected, false when the blind time
 *               after a detection ends, also when that is because the settings
 *               change or the detector is disabled.
 */
typedef void (*pyd1598_callback_t)(bool motion);

/**
 * @brief Initialize the detector, powered down.
 *
 * @param callback Motion callback.
 *
 * @return 0 on success, -ENODEV if there is no detector.
 */
int pyd1598_init(pyd1598_callback_t callback);

/**
 * @brief Change the detection settings.
 *
 * The settings are written to the detector if it is enabled.
 *
 * @param filter_source Signal source (0: band-pass filtered PIR signal).
 * @param window_time Window time: 2 s + window_time * 2 s.
 * @param pulse_counter Number of pulses in the window: pulse_counter + 1.
 * @param blind_time Time in seconds after a detection before the next one, at least 1 s is used.
 * @param threshold Detection threshold.
 */
void pyd1598_set_settings(uint8_t filter_source, uint8_t window_time, uint8_t pulse_counter,
			  uint16_t blind_time, uint8_t threshold);

/**
 * @brief Power up and configure, or power down the detector.
 *
 * @param enable True to enable motion detection.
 */
void pyd1598_set_state(bool enable);

#endif /* PUSH7_PYD1598_H_ */
