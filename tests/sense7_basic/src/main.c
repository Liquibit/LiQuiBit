/*
 * Copyright (c) 2026 LiQuiBit
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/* The sensors of the SENSE7 and file 53, on emulated sensors which can fail */

#include <errno.h>
#include <string.h>

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/byteorder.h>
#include <zephyr/sys/util.h>
#include <zephyr/ztest.h>

#include <liquibit/d7_file.h>
#include <liquibit/device_state_file.h>
#include <liquibit/little_queue.h>

#include "bootstrap.h"
#include "pressure_file.h"
#include "scheduler.h"
#include "sensors.h"
#include "sensors_emul.h"

/* Module of the sources of the SENSE7 application */
LOG_MODULE_REGISTER(sense7_basic, LOG_LEVEL_INF);

#define TIMEOUT K_SECONDS(5)

/* The sensor is never ready, and its data registers after power-on */
#define NEVER_READY      1000
#define MAX_POLLS        51
#define NO_DATA_TEMP     1274
#define NO_DATA_PRESSURE 13055

#define BMP5_REG_INT_STATUS    0x27
#define BMP5_REG_ODR_CONFIG    0x37
#define BMP5_STANDBY           0x80
#define BMA400_REG_ACC_CONFIG0 0x19
#define STHS34PF80_REG_CTRL1   0x20

static K_SEM_DEFINE(stack_ready, 0, 1);
static K_SEM_DEFINE(call_done, 0, 1);

static void check_sample(int32_t polls, int32_t temperature, int32_t pressure)
{
	struct pressure_sample sample;

	zassert_ok(sensors_read_pressure(&sample));
	zassert_equal(sample.polls, polls, "%d polls", sample.polls);
	zassert_equal(sample.temperature, temperature, "Temperature %d", sample.temperature);
	zassert_equal(sample.pressure, pressure, "Pressure %d", sample.pressure);
	zassert_equal(sensors_emul_get_reg(SENSORS_EMUL_BMP5, BMP5_REG_ODR_CONFIG), BMP5_STANDBY);
}

ZTEST(sense7_sensors, test_measurement)
{
	check_sample(SENSORS_EMUL_POLLS, 215, 10132);

	/* Not the data of the first measurement */
	sensors_emul_set_measurement(20 * 65536, 100000 * 64, 0);
	check_sample(0, 200, 10000);
	sensors_emul_set_measurement(20 * 65536, 100000 * 64, MAX_POLLS);
	check_sample(MAX_POLLS, 200, 10000);
}

ZTEST(sense7_sensors, test_values)
{
	static const struct {
		int32_t raw_temperature;
		uint32_t raw_pressure;
		int32_t temperature;
		int32_t pressure;
	} values[] = {
		{0, 0, 0, 0},
		/* Cut off towards zero: 0.99 and -0.99 of a tenth */
		{6488, 639, 0, 0},
		{-6488, 640, 0, 1},
		{-6554, 641, -1, 1},
		/* -12.34 C, 987.65 hPa */
		{-808714, 6320960, -123, 9876},
		/* The limits of the sensor: -40 C and 300 hPa, 85 C and 1250 hPa */
		{-40 * 65536, 30000 * 64, -400, 3000},
		{85 * 65536, 125000 * 64, 850, 12500},
	};

	ARRAY_FOR_EACH_PTR(values, value) {
		sensors_emul_set_measurement(value->raw_temperature, value->raw_pressure, 1);
		check_sample(1, value->temperature, value->pressure);
	}
}

/* The original firmware sends what is in the registers then, and so does this one */
ZTEST(sense7_sensors, test_never_ready)
{
	int64_t start = k_uptime_get();

	sensors_emul_set_measurement(0, 0, NEVER_READY);
	check_sample(MAX_POLLS, NO_DATA_TEMP, NO_DATA_PRESSURE);
	zassert_true((k_uptime_get() - start) < 100);
}

/* A status left from an earlier measurement does not end the next one */
ZTEST(sense7_sensors, test_old_data_ready)
{
	sensors_emul_set_reg(SENSORS_EMUL_BMP5, BMP5_REG_INT_STATUS, 0x01);
	check_sample(SENSORS_EMUL_POLLS, 215, 10132);
}

ZTEST(sense7_sensors, test_no_answer)
{
	struct pressure_sample sample;

	sensors_emul_set_answers(SENSORS_EMUL_BMP5, 0);
	zassert_equal(sensors_read_pressure(&sample), -EIO);

	sensors_emul_reset();
	check_sample(SENSORS_EMUL_POLLS, 215, 10132);
}

/* Whichever transfer fails, the measurement ends with an error and the next one works */
ZTEST(sense7_sensors, test_answers_stop)
{
	struct pressure_sample sample;
	int count = 0;

	while (true) {
		sensors_emul_set_answers(SENSORS_EMUL_BMP5, count);
		if (sensors_read_pressure(&sample) == 0) {
			break;
		}
		sensors_emul_set_answers(SENSORS_EMUL_BMP5, -1);
		check_sample(SENSORS_EMUL_POLLS, 215, 10132);
		count++;
		zassert_true(count < 100);
	}
	/* At least the ID, 6 to start, the status, the data and the standby mode */
	zassert_true(count >= (10 + SENSORS_EMUL_POLLS), "Only %d transfers", count);
}

ZTEST(sense7_sensors, test_other_device)
{
	struct pressure_sample sample;

	/* The other ID of the BMP5xx */
	sensors_emul_set_reg(SENSORS_EMUL_BMP5, 0x01, 0x51);
	check_sample(SENSORS_EMUL_POLLS, 215, 10132);

	sensors_emul_reset();
	sensors_emul_set_reg(SENSORS_EMUL_BMP5, 0x01, 0x60);
	zassert_equal(sensors_read_pressure(&sample), -ENODEV);
	zassert_equal(sensors_emul_get_reg(SENSORS_EMUL_BMP5, BMP5_REG_ODR_CONFIG), 0);
}

static void wake_unused(void)
{
	sensors_emul_set_reg(SENSORS_EMUL_BMA400, BMA400_REG_ACC_CONFIG0, 0x02);
	/* Block data update and 2 Hz */
	sensors_emul_set_reg(SENSORS_EMUL_STHS34PF80, STHS34PF80_REG_CTRL1, 0x14);
}

ZTEST(sense7_sensors, test_sleep)
{
	wake_unused();
	sensors_sleep_unused();
	zassert_equal(sensors_emul_get_reg(SENSORS_EMUL_BMA400, BMA400_REG_ACC_CONFIG0), 0);
	zassert_equal(sensors_emul_get_reg(SENSORS_EMUL_STHS34PF80, STHS34PF80_REG_CTRL1), 0x10);
}

ZTEST(sense7_sensors, test_sleep_no_answer)
{
	wake_unused();
	sensors_emul_set_answers(SENSORS_EMUL_BMA400, 0);
	sensors_sleep_unused();
	zassert_equal(sensors_emul_get_reg(SENSORS_EMUL_STHS34PF80, STHS34PF80_REG_CTRL1), 0x10);

	sensors_emul_reset();
	wake_unused();
	sensors_emul_set_answers(SENSORS_EMUL_STHS34PF80, 0);
	sensors_sleep_unused();
	zassert_equal(sensors_emul_get_reg(SENSORS_EMUL_BMA400, BMA400_REG_ACC_CONFIG0), 0);
}

static void reset_sensors(void *fixture)
{
	ARG_UNUSED(fixture);

	sensors_emul_reset();
}

ZTEST_SUITE(sense7_sensors, NULL, NULL, reset_sensors, NULL, NULL);

static void stack_call_task(void *arg)
{
	void (*fn)(void) = *(void (**)(void))arg;

	fn();
	k_sem_give(&call_done);
}

/* Run a function on the Sub-IoT thread, which owns the stack, and wait for its end */
static void run_on_stack(void (*fn)(void))
{
	static void (*call)(void);

	call = fn;
	zassert_ok(sched_post_task_prio(&stack_call_task, MAX_PRIORITY, &call));
	zassert_ok(k_sem_take(&call_done, TIMEOUT), "Stack call timed out");
}

void bootstrap(void *arg)
{
	ARG_UNUSED(arg);

	little_queue_init();
	(void)device_state_files_initialize();
	(void)pressure_files_initialize();

	(void)sched_register_task(&stack_call_task);
	k_sem_give(&stack_ready);
}

static uint8_t file[12];
static uint8_t config[5];

static void read_file(void)
{
	zassert_ok(d7_file_read(PRESSURE_FILE_ID, file, sizeof(file)));
}

static void clear_file(void)
{
	memset(file, 0, sizeof(file));
	(void)d7_file_write(PRESSURE_FILE_ID, file, sizeof(file));
}

static void read_config(void)
{
	zassert_ok(d7_file_read(PRESSURE_CONFIG_FILE_ID, config, sizeof(config)));
}

static void write_config(void)
{
	zassert_ok(d7_file_write(PRESSURE_CONFIG_FILE_ID, config, sizeof(config)));
}

static void enable(void)
{
	pressure_file_set_measure_state(true);
}

static void disable(void)
{
	pressure_file_set_measure_state(false);
}

static void check_file(uint32_t polls, uint32_t temperature, uint32_t pressure)
{
	uint8_t expected[12];

	sys_put_le32(polls, &expected[0]);
	sys_put_le32(temperature, &expected[4]);
	sys_put_le32(pressure, &expected[8]);

	run_on_stack(read_file);
	zassert_mem_equal(file, expected, sizeof(expected));
}

ZTEST(sense7_pressure_file, test_periodic)
{
	/* Every 20 s, enabled */
	const uint8_t expected[5] = {20, 0, 0, 0, 1};

	zassert_mem_equal(config, expected, sizeof(expected));

	run_on_stack(enable);
	k_sleep(K_MSEC(19500));
	check_file(0, 0, 0);
	k_sleep(K_SECONDS(1));
	check_file(SENSORS_EMUL_POLLS, 215, 10132);

	sensors_emul_set_measurement(20 * 65536, 100000 * 64, 7);
	k_sleep(K_SECONDS(20));
	check_file(7, 200, 10000);
}

/* A sensor without an answer writes nothing, and is measured again */
ZTEST(sense7_pressure_file, test_no_answer)
{
	sensors_emul_set_answers(SENSORS_EMUL_BMP5, 0);
	run_on_stack(enable);
	k_sleep(K_SECONDS(50));
	check_file(0, 0, 0);

	sensors_emul_set_answers(SENSORS_EMUL_BMP5, -1);
	k_sleep(K_SECONDS(20));
	check_file(SENSORS_EMUL_POLLS, 215, 10132);
}

/* The configuration file, as written over the air */
ZTEST(sense7_pressure_file, test_config)
{
	run_on_stack(enable);
	config[0] = 2;
	run_on_stack(write_config);
	k_sleep(K_MSEC(2500));
	check_file(SENSORS_EMUL_POLLS, 215, 10132);

	/* Disabled */
	config[4] = 0;
	run_on_stack(write_config);
	sensors_emul_set_measurement(20 * 65536, 100000 * 64, 7);
	k_sleep(K_SECONDS(60));
	check_file(SENSORS_EMUL_POLLS, 215, 10132);
}

static uint8_t state_config[7];

static void read_state_config(void)
{
	zassert_ok(d7_file_read(DEVICE_STATE_CONFIG_FILE_ID, state_config, sizeof(state_config)));
}

ZTEST(sense7_pressure_file, test_default_tx_power)
{
	run_on_stack(read_state_config);
	zassert_equal(state_config[6], 10);
}

static void *pressure_file_setup(void)
{
	zassert_ok(k_sem_take(&stack_ready, K_SECONDS(10)), "Stack not started");

	return NULL;
}

static void pressure_file_before(void *fixture)
{
	ARG_UNUSED(fixture);

	sensors_emul_reset();
	run_on_stack(clear_file);
	run_on_stack(read_config);
}

static void pressure_file_after(void *fixture)
{
	ARG_UNUSED(fixture);

	run_on_stack(disable);
	config[0] = 20;
	config[4] = 1;
	run_on_stack(write_config);
}

ZTEST_SUITE(sense7_pressure_file, NULL, pressure_file_setup, pressure_file_before,
	    pressure_file_after, NULL);
