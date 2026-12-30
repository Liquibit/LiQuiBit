/*
 * Copyright (c) 2026 LiQuiBit
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * The pressure sensor is read here and not by the Zephyr driver, which does
 * not fit in the RAM of the STM32L072. The registers are written as the
 * original firmware did.
 */

#include <errno.h>

#include <zephyr/devicetree.h>
#include <zephyr/drivers/i2c.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/byteorder.h>
#include <zephyr/sys/util.h>

#include "sensors.h"

LOG_MODULE_DECLARE(sense7_basic, LOG_LEVEL_INF);

/* Bosch BMP580, BMP581 or BMP585: chip ID 0x50 or 0x51 */
#define BMP5_REG_CHIP_ID        0x01
#define BMP5_CHIP_ID            0x50
#define BMP5_CHIP_ID_MASK       0xFE
#define BMP5_REG_INT_CONFIG     0x14
#define BMP5_INT_CONFIG_MASK    GENMASK(3, 0)
#define BMP5_INT_EN_ACTIVE_HIGH (BIT(3) | BIT(1))
#define BMP5_REG_INT_SOURCE     0x15
#define BMP5_REG_TEMP_DATA      0x1D
#define BMP5_REG_INT_STATUS     0x27
#define BMP5_INT_DATA_READY     BIT(0)
#define BMP5_REG_OSR_CONFIG     0x36
#define BMP5_PRESS_EN           BIT(6)
#define BMP5_REG_ODR_CONFIG     0x37
#define BMP5_STANDBY            BIT(7) /* and not deep standby */
#define BMP5_FORCED             (BIT(7) | 2)
#define BMP5_STANDBY_TIME_US    2500
#define BMP5_MAX_POLLS          51

/* Bosch BMA400 accelerometer */
#define BMA400_ADDR            0x14
#define BMA400_REG_CHIP_ID     0x00
#define BMA400_CHIP_ID         0x90
#define BMA400_REG_ACC_CONFIG0 0x19
#define BMA400_POWER_MODE_MASK GENMASK(1, 0)
#define BMA400_REG_CMD         0x7E
#define BMA400_CMD_SOFT_RESET  0xB6
#define BMA400_SOFT_RESET_MS   5

/* ST STHS34PF80 infrared sensor */
#define STHS34PF80_ADDR         0x5A
#define STHS34PF80_REG_WHO_AM_I 0x0F
#define STHS34PF80_ID           0xD3
#define STHS34PF80_REG_CTRL1    0x20
#define STHS34PF80_ODR_MASK     GENMASK(3, 0)

static const struct i2c_dt_spec bmp5 = I2C_DT_SPEC_GET(DT_NODELABEL(bmp581));

static int check_id(uint16_t addr, uint8_t reg, uint8_t mask, uint8_t id)
{
	uint8_t value;
	int ret;

	ret = i2c_reg_read_byte(bmp5.bus, addr, reg, &value);
	if (ret != 0) {
		return ret;
	}

	return ((value & mask) == id) ? 0 : -ENODEV;
}

static int start_measurement(void)
{
	uint8_t status;
	int ret;

	ret = i2c_reg_write_byte_dt(&bmp5, BMP5_REG_ODR_CONFIG, BMP5_STANDBY);
	if (ret != 0) {
		return ret;
	}
	k_usleep(BMP5_STANDBY_TIME_US);

	/* Pressure and temperature, both without oversampling */
	ret = i2c_reg_write_byte_dt(&bmp5, BMP5_REG_OSR_CONFIG, BMP5_PRESS_EN);
	if (ret == 0) {
		ret = i2c_reg_update_byte_dt(&bmp5, BMP5_REG_INT_CONFIG, BMP5_INT_CONFIG_MASK,
					     BMP5_INT_EN_ACTIVE_HIGH);
	}
	if (ret == 0) {
		ret = i2c_reg_write_byte_dt(&bmp5, BMP5_REG_INT_SOURCE, BMP5_INT_DATA_READY);
	}
	if (ret == 0) {
		/* Reading clears the status, also that of an earlier measurement */
		ret = i2c_reg_read_byte_dt(&bmp5, BMP5_REG_INT_STATUS, &status);
	}
	if (ret == 0) {
		ret = i2c_reg_write_byte_dt(&bmp5, BMP5_REG_ODR_CONFIG, BMP5_FORCED);
	}

	return ret;
}

static int read_measurement(struct pressure_sample *sample)
{
	uint8_t data[6];
	uint8_t status;
	int32_t raw_temperature;
	int32_t polls = 0;
	int ret;

	ret = i2c_reg_read_byte_dt(&bmp5, BMP5_REG_INT_STATUS, &status);
	while ((ret == 0) && ((status & BMP5_INT_DATA_READY) == 0U) && (polls < BMP5_MAX_POLLS)) {
		ret = i2c_reg_read_byte_dt(&bmp5, BMP5_REG_INT_STATUS, &status);
		polls++;
	}
	if (ret == 0) {
		/* Also without data ready, as the original firmware: the number of polls tells */
		ret = i2c_burst_read_dt(&bmp5, BMP5_REG_TEMP_DATA, data, sizeof(data));
	}
	if (ret == 0) {
		ret = i2c_reg_write_byte_dt(&bmp5, BMP5_REG_ODR_CONFIG, BMP5_STANDBY);
	}
	if (ret != 0) {
		return ret;
	}

	if ((status & BMP5_INT_DATA_READY) == 0U) {
		LOG_WRN("Pressure sensor not ready");
	}

	/* In 1/65536 degree Celsius and 1/64 Pa. Cut off and not rounded, as the original */
	raw_temperature = sign_extend(sys_get_le24(&data[0]), 23);
	sample->polls = polls;
	sample->temperature = (raw_temperature * 10) / 65536;
	sample->pressure = (int32_t)(sys_get_le24(&data[3]) / (64U * 10U));

	return 0;
}

int sensors_read_pressure(struct pressure_sample *sample)
{
	int ret;

	if (!i2c_is_ready_dt(&bmp5)) {
		return -ENODEV;
	}

	ret = check_id(bmp5.addr, BMP5_REG_CHIP_ID, BMP5_CHIP_ID_MASK, BMP5_CHIP_ID);
	if (ret == 0) {
		ret = start_measurement();
	}
	if (ret == 0) {
		ret = read_measurement(sample);
	}
	if (ret != 0) {
		/* A sensor which was read during a reset can keep SDA low */
		(void)i2c_recover_bus(bmp5.bus);
	}

	return ret;
}

static int sleep_accelerometer(void)
{
	int ret;

	ret = check_id(BMA400_ADDR, BMA400_REG_CHIP_ID, 0xFF, BMA400_CHIP_ID);
	if (ret == 0) {
		ret = i2c_reg_write_byte(bmp5.bus, BMA400_ADDR, BMA400_REG_CMD,
					 BMA400_CMD_SOFT_RESET);
	}
	if (ret == 0) {
		k_msleep(BMA400_SOFT_RESET_MS);
		ret = i2c_reg_update_byte(bmp5.bus, BMA400_ADDR, BMA400_REG_ACC_CONFIG0,
					  BMA400_POWER_MODE_MASK, 0);
	}

	return ret;
}

static int sleep_infrared(void)
{
	int ret;

	ret = check_id(STHS34PF80_ADDR, STHS34PF80_REG_WHO_AM_I, 0xFF, STHS34PF80_ID);
	if (ret == 0) {
		ret = i2c_reg_update_byte(bmp5.bus, STHS34PF80_ADDR, STHS34PF80_REG_CTRL1,
					  STHS34PF80_ODR_MASK, 0);
	}

	return ret;
}

void sensors_sleep_unused(void)
{
	int ret;

	if (!device_is_ready(bmp5.bus)) {
		return;
	}

	ret = sleep_accelerometer();
	if (ret != 0) {
		/* A sensor which was read during the last reset can keep SDA low */
		(void)i2c_recover_bus(bmp5.bus);
		ret = sleep_accelerometer();
	}
	if (ret != 0) {
		LOG_WRN("Accelerometer not put to sleep (%d)", ret);
	}

	ret = sleep_infrared();
	if (ret != 0) {
		LOG_WRN("Infrared sensor not put to sleep (%d)", ret);
	}
}
