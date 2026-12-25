/*
 * Copyright (c) 2026 LiQuiBit
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * The battery voltage is read with the sensor API from the vbatt
 * voltage-divider node. The read runs on the sensor work queue so that the
 * Sub-IoT scheduler thread never blocks on the ADC.
 *
 * The ADC driver leaves the ADC and its voltage regulator on after a
 * conversion, in STOP mode too, so the ADC is suspended between the
 * measurements. Nothing else uses it.
 */

#include <errno.h>

#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/sensor.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/pm/device.h>
#include <zephyr/sys/atomic.h>

#include <liquibit/battery.h>
#include <liquibit/sensor_work.h>

LOG_MODULE_DECLARE(liquibit, CONFIG_LIQUIBIT_LOG_LEVEL);

#define VBATT_NODE DT_NODELABEL(vbatt)

#if DT_NODE_HAS_STATUS_OKAY(VBATT_NODE) && defined(CONFIG_VOLTAGE_DIVIDER)
#define HAS_BATTERY 1
#else
#define HAS_BATTERY 0
#endif

static task_t done_task;
static atomic_t voltage_mv = ATOMIC_INIT(-ENODEV);

#if HAS_BATTERY
static const struct device *const vbatt = DEVICE_DT_GET(VBATT_NODE);
static const struct device *const vbatt_adc = DEVICE_DT_GET(DT_IO_CHANNELS_CTLR(VBATT_NODE));

static int adc_power(enum pm_device_action action)
{
	int ret = IS_ENABLED(CONFIG_PM_DEVICE) ? pm_device_action_run(vbatt_adc, action) : 0;

	/* Already in that state, or a driver without power management */
	return ((ret == -EALREADY) || (ret == -ENOSYS) || (ret == -ENOTSUP)) ? 0 : ret;
}
#endif

static int read_voltage(void)
{
#if HAS_BATTERY
	struct sensor_value value;
	int64_t microvolts;
	int ret;

	if (!device_is_ready(vbatt)) {
		return -ENODEV;
	}

	ret = adc_power(PM_DEVICE_ACTION_RESUME);
	if (ret == 0) {
		ret = sensor_sample_fetch(vbatt);
	}
	(void)adc_power(PM_DEVICE_ACTION_SUSPEND);
	if (ret == 0) {
		ret = sensor_channel_get(vbatt, SENSOR_CHAN_VOLTAGE, &value);
	}
	if (ret != 0) {
		LOG_ERR("Battery measurement failed (%d)", ret);
		return ret;
	}

	/* Rounded to the nearest millivolt, as the original firmware did */
	microvolts = sensor_value_to_micro(&value);

	return (int)((microvolts >= 0) ? ((microvolts + 500) / 1000) : ((microvolts - 500) / 1000));
#else
	return -ENODEV;
#endif
}

static void measure_handler(struct k_work *work)
{
	ARG_UNUSED(work);

	atomic_set(&voltage_mv, read_voltage());

	if (done_task != NULL) {
		(void)sched_post_task(done_task);
	}
}

static K_WORK_DEFINE(measure_work, measure_handler);

int battery_init(task_t done)
{
	done_task = done;

#if HAS_BATTERY
	if (device_is_ready(vbatt_adc)) {
		(void)adc_power(PM_DEVICE_ACTION_SUSPEND);
	}
#endif

	return sched_register_task(done);
}

void battery_measure(void)
{
	(void)sensor_work_submit(&measure_work);
}

int battery_get_voltage_mv(void)
{
	return (int)atomic_get(&voltage_mv);
}
