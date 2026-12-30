/*
 * Copyright (c) 2026 LiQuiBit
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#define DT_DRV_COMPAT bosch_bmp581

#include <errno.h>
#include <string.h>

#include <zephyr/device.h>
#include <zephyr/drivers/emul.h>
#include <zephyr/drivers/i2c.h>
#include <zephyr/drivers/i2c_emul.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/byteorder.h>
#include <zephyr/sys/util.h>

#include "sensors_emul.h"

/* BMP5xx */
#define BMP5_REG_CHIP_ID     0x01
#define BMP5_REG_INT_CONFIG  0x14
#define BMP5_REG_INT_SOURCE  0x15
#define BMP5_REG_TEMP_DATA   0x1D
#define BMP5_REG_PRESS_DATA  0x20
#define BMP5_REG_INT_STATUS  0x27
#define BMP5_REG_OSR_CONFIG  0x36
#define BMP5_REG_ODR_CONFIG  0x37
#define BMP5_INT_EN          BIT(3)
#define BMP5_DATA_READY      BIT(0)
#define BMP5_POR             BIT(4)
#define BMP5_PRESS_EN        BIT(6)
#define BMP5_DEEP_DISABLE    BIT(7)
#define BMP5_MODE_MASK       GENMASK(1, 0)
#define BMP5_MODE_FORCED     2
#define BMP5_STANDBY_TIME_US 2500
#define BMP5_NO_DATA         0x7F7F7F

/* BMA400 and STHS34PF80 */
#define BMA400_REG_CMD        0x7E
#define BMA400_CMD_SOFT_RESET 0xB6

struct sensor {
	struct i2c_emul i2c;
	uint8_t reg[128];
	/* Transfers it still answers, negative: all */
	int answers;
};

static int sensor_transfer(const struct emul *target, struct i2c_msg *msgs, int num_msgs, int addr);

static const struct i2c_emul_api sensor_api = {
	.transfer = sensor_transfer,
};

static struct sensor sensors[] = {
	/* The I2C emulator of this one comes from the devicetree */
	{.i2c.addr = SENSORS_EMUL_BMP5},
	{.i2c = {.addr = SENSORS_EMUL_BMA400, .api = &sensor_api}},
	{.i2c = {.addr = SENSORS_EMUL_STHS34PF80, .api = &sensor_api}},
};

static struct sensor *const bmp5 = &sensors[0];

static int32_t next_temperature;
static uint32_t next_pressure;
static int next_polls;
/* Status reads left until the measurement is ready, negative: no measurement */
static int polls_left;
static k_ticks_t standby_start;

static struct sensor *find_sensor(uint16_t addr)
{
	ARRAY_FOR_EACH_PTR(sensors, sensor) {
		if (sensor->i2c.addr == addr) {
			return sensor;
		}
	}

	return NULL;
}

static void reset_sensor(struct sensor *sensor)
{
	memset(sensor->reg, 0, sizeof(sensor->reg));

	switch (sensor->i2c.addr) {
	case SENSORS_EMUL_BMP5:
		sensor->reg[BMP5_REG_CHIP_ID] = 0x50;
		sensor->reg[BMP5_REG_INT_STATUS] = BMP5_POR;
		sys_put_le24(BMP5_NO_DATA, &sensor->reg[BMP5_REG_TEMP_DATA]);
		sys_put_le24(BMP5_NO_DATA, &sensor->reg[BMP5_REG_PRESS_DATA]);
		polls_left = -1;
		break;
	case SENSORS_EMUL_BMA400:
		sensor->reg[0x00] = 0x90;
		break;
	default:
		sensor->reg[0x0F] = 0xD3;
		break;
	}
}

static void write_odr_config(uint8_t value)
{
	uint8_t old = bmp5->reg[BMP5_REG_ODR_CONFIG];

	if (((old & BMP5_DEEP_DISABLE) == 0U) && ((value & BMP5_DEEP_DISABLE) != 0U)) {
		standby_start = k_uptime_ticks();
	}

	if ((value & BMP5_MODE_MASK) == BMP5_MODE_FORCED) {
		/* Ignored in deep standby, and until the sensor has left it */
		if (((old & BMP5_DEEP_DISABLE) != 0U) &&
		    (k_ticks_to_us_floor64(k_uptime_ticks() - standby_start) >=
		     BMP5_STANDBY_TIME_US)) {
			polls_left = next_polls;
		}
	}
}

static uint8_t read_int_status(void)
{
	uint8_t status = bmp5->reg[BMP5_REG_INT_STATUS];
	uint32_t pressure = BMP5_NO_DATA;

	bmp5->reg[BMP5_REG_INT_STATUS] = 0U;

	if (polls_left < 0) {
		return status;
	}
	if (polls_left-- > 0) {
		return status;
	}

	/* The measurement is ready, and the sensor in standby again */
	bmp5->reg[BMP5_REG_ODR_CONFIG] &= ~BMP5_MODE_MASK;
	if ((bmp5->reg[BMP5_REG_OSR_CONFIG] & BMP5_PRESS_EN) != 0U) {
		pressure = next_pressure;
	}
	sys_put_le24((uint32_t)next_temperature, &bmp5->reg[BMP5_REG_TEMP_DATA]);
	sys_put_le24(pressure, &bmp5->reg[BMP5_REG_PRESS_DATA]);

	if (((bmp5->reg[BMP5_REG_INT_CONFIG] & BMP5_INT_EN) != 0U) &&
	    ((bmp5->reg[BMP5_REG_INT_SOURCE] & BMP5_DATA_READY) != 0U)) {
		status |= BMP5_DATA_READY;
	}

	return status;
}

static void write_reg(struct sensor *sensor, uint8_t reg, uint8_t value)
{
	if ((sensor->i2c.addr == SENSORS_EMUL_BMA400) && (reg == BMA400_REG_CMD)) {
		if (value == BMA400_CMD_SOFT_RESET) {
			reset_sensor(sensor);
		}
		return;
	}

	if ((sensor == bmp5) && (reg == BMP5_REG_ODR_CONFIG)) {
		write_odr_config(value);
	}
	sensor->reg[reg] = value;
}

static uint8_t read_reg(struct sensor *sensor, uint8_t reg)
{
	if ((sensor == bmp5) && (reg == BMP5_REG_INT_STATUS)) {
		return read_int_status();
	}

	return sensor->reg[reg];
}

/* A register address, followed by the bytes to write or by a read */
static int sensor_transfer(const struct emul *target, struct i2c_msg *msgs, int num_msgs, int addr)
{
	struct sensor *sensor = find_sensor(addr);
	uint8_t reg = 0U;
	bool has_reg = false;

	ARG_UNUSED(target);

	if (sensor->answers == 0) {
		return -EIO;
	}
	if (sensor->answers > 0) {
		sensor->answers--;
	}

	for (int i = 0; i < num_msgs; i++) {
		for (uint32_t j = 0; j < msgs[i].len; j++) {
			if ((msgs[i].flags & I2C_MSG_READ) != 0U) {
				msgs[i].buf[j] = read_reg(sensor, reg++ & 0x7F);
			} else if (!has_reg) {
				reg = msgs[i].buf[j];
				has_reg = true;
			} else {
				write_reg(sensor, reg++ & 0x7F, msgs[i].buf[j]);
			}
		}
	}

	return 0;
}

void sensors_emul_reset(void)
{
	ARRAY_FOR_EACH_PTR(sensors, sensor) {
		reset_sensor(sensor);
		sensor->answers = -1;
	}
	sensors_emul_set_measurement(SENSORS_EMUL_TEMPERATURE, SENSORS_EMUL_PRESSURE,
				     SENSORS_EMUL_POLLS);
}

void sensors_emul_set_measurement(int32_t temperature, uint32_t pressure, int polls)
{
	next_temperature = temperature;
	next_pressure = pressure;
	next_polls = polls;
}

void sensors_emul_set_answers(uint16_t addr, int count)
{
	find_sensor(addr)->answers = count;
}

uint8_t sensors_emul_get_reg(uint16_t addr, uint8_t reg)
{
	return find_sensor(addr)->reg[reg];
}

void sensors_emul_set_reg(uint16_t addr, uint8_t reg, uint8_t value)
{
	find_sensor(addr)->reg[reg] = value;
}

static int sensors_emul_init(const struct emul *target, const struct device *parent)
{
	sensors_emul_reset();

	ARRAY_FOR_EACH_PTR(sensors, sensor) {
		if (sensor != bmp5) {
			sensor->i2c.target = target;
			(void)i2c_emul_register(parent, &sensor->i2c);
		}
	}

	return 0;
}

/* The emulated bus needs a device, which the driver would define */
DEVICE_DT_INST_DEFINE(0, NULL, NULL, NULL, NULL, POST_KERNEL, CONFIG_APPLICATION_INIT_PRIORITY,
		      NULL);
EMUL_DT_INST_DEFINE(0, sensors_emul_init, NULL, NULL, &sensor_api, NULL);
