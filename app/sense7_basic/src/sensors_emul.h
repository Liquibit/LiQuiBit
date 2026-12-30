/*
 * Copyright (c) 2026 LiQuiBit
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * The three sensors of the SENSE7 on the emulated I2C bus, as far as
 * sensors.c uses them. The emulator of Zephyr for the BMP581 does not model
 * the forced mode.
 */

#ifndef SENSE7_SENSORS_EMUL_H_
#define SENSE7_SENSORS_EMUL_H_

#include <stdint.h>

#define SENSORS_EMUL_BMP5       0x46
#define SENSORS_EMUL_BMA400     0x14
#define SENSORS_EMUL_STHS34PF80 0x5A

/* Raw temperature, raw pressure and polls until data ready at boot: 21.5 C and 1013.2 hPa */
#define SENSORS_EMUL_TEMPERATURE 1409286
#define SENSORS_EMUL_PRESSURE    6484800
#define SENSORS_EMUL_POLLS       3

/* State after power-on, and every sensor answers */
void sensors_emul_reset(void);

/* Result of the next measurements, and the number of polls before it is ready */
void sensors_emul_set_measurement(int32_t temperature, uint32_t pressure, int polls);

/* Number of transfers a sensor answers from now on, negative: all */
void sensors_emul_set_answers(uint16_t addr, int count);

uint8_t sensors_emul_get_reg(uint16_t addr, uint8_t reg);
void sensors_emul_set_reg(uint16_t addr, uint8_t reg, uint8_t value);

#endif /* SENSE7_SENSORS_EMUL_H_ */
