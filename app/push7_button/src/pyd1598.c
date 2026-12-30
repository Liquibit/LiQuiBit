/*
 * Copyright (c) 2026 LiQuiBit
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * The 25-bit configuration word is shifted into SERIN, most significant bit
 * first. Each bit starts with a short low-high transition, the data level is
 * then held for about 100 us. In wake-up mode, the detector drives DOCI high
 * on motion until the host drives DOCI low.
 */

#include <errno.h>

#include <zephyr/devicetree.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/irq.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/util.h>

#include "pyd1598.h"
#include "scheduler.h"
#include "timer.h"

LOG_MODULE_DECLARE(push7_button, LOG_LEVEL_INF);

#define PYD1598_NODE DT_COMPAT_GET_ANY_STATUS_OKAY(excelitas_pyd1598)

#if DT_NODE_EXISTS(PYD1598_NODE)

/* Configuration word fields */
#define CONF_FACTORY_PARAMS 0x10
#define CONF_FILTER_SOURCE  GENMASK(6, 5)
#define CONF_OPERATION_MODE GENMASK(8, 7)
#define CONF_WINDOW_TIME    GENMASK(10, 9)
#define CONF_PULSE_COUNTER  GENMASK(12, 11)
#define CONF_BLIND_TIME     GENMASK(16, 13)
#define CONF_THRESHOLD      GENMASK(24, 17)
#define CONF_BITS           25

#define MODE_WAKE_UP 2

/* Timings in microseconds */
#define SERIN_DATA_HOLD_US 100
#define SERIN_LATCH_US     600
#define DOCI_CLEAR_US      500

/*
 * Shortest time between two detections in seconds, also for a configured blind time of 0: without
 * it, a detector that keeps DOCI high would be handled again and again without a pause
 */
#define BLIND_TIME_MIN 1U

static const struct gpio_dt_spec serin = GPIO_DT_SPEC_GET(PYD1598_NODE, serin_gpios);
static const struct gpio_dt_spec doci = GPIO_DT_SPEC_GET(PYD1598_NODE, doci_gpios);
static const struct gpio_dt_spec supply = GPIO_DT_SPEC_GET_OR(PYD1598_NODE, supply_gpios, {0});

static struct gpio_callback doci_callback;
static pyd1598_callback_t motion_cb;
static uint32_t current_config;
static uint16_t blind_time_sec;
static bool present;
static bool enabled;
/* The first event after enabling the detector is ignored */
static bool booted;
/* Motion is reported, its end is not yet */
static bool motion_active;

static uint32_t build_config(uint8_t filter_source, uint8_t window_time, uint8_t pulse_counter,
			     uint8_t threshold)
{
	/* The blind time of the detector is not used, it is handled by the host */
	return CONF_FACTORY_PARAMS | FIELD_PREP(CONF_FILTER_SOURCE, filter_source) |
	       FIELD_PREP(CONF_OPERATION_MODE, MODE_WAKE_UP) |
	       FIELD_PREP(CONF_WINDOW_TIME, window_time) |
	       FIELD_PREP(CONF_PULSE_COUNTER, pulse_counter) | FIELD_PREP(CONF_BLIND_TIME, 0) |
	       FIELD_PREP(CONF_THRESHOLD, threshold);
}

/*
 * The low and high pulses that clock a bit in have to last 200 ns to 2 us. The time between two
 * calls of the GPIO driver is within that range on the STM32L0. k_busy_wait() is not usable: the
 * system timer runs on the 32768 Hz LSE, so its shortest wait takes about 30 us.
 */
static void write_config(uint32_t config)
{
	for (int bit = CONF_BITS - 1; bit >= 0; bit--) {
		unsigned int key = irq_lock();

		(void)gpio_pin_set_dt(&serin, 0);
		(void)gpio_pin_set_dt(&serin, 1);
		(void)gpio_pin_set_dt(&serin, (int)((config >> bit) & 1U));
		k_busy_wait(SERIN_DATA_HOLD_US);

		irq_unlock(key);
	}

	(void)gpio_pin_set_dt(&serin, 0);
	k_busy_wait(SERIN_LATCH_US);
}

static void process_interrupt(void *arg);
static void reset_doci(void *arg);

/* At the end of the blind time, or when it is cut short */
static void end_motion(void)
{
	(void)timer_cancel_task(&reset_doci);

	if (motion_active) {
		motion_active = false;
		if (motion_cb != NULL) {
			motion_cb(false);
		}
	}
}

static void reset_doci(void *arg)
{
	ARG_UNUSED(arg);

	end_motion();

	(void)gpio_pin_interrupt_configure_dt(&doci, GPIO_INT_DISABLE);
	(void)gpio_pin_configure_dt(&doci, GPIO_OUTPUT_INACTIVE);
	k_busy_wait(DOCI_CLEAR_US);
	(void)gpio_pin_configure_dt(&doci, GPIO_INPUT);
	(void)gpio_pin_interrupt_configure_dt(&doci, GPIO_INT_EDGE_TO_ACTIVE);

	/* Motion before the interrupt was enabled gives no edge: the detector keeps DOCI high */
	if (gpio_pin_get_dt(&doci) > 0) {
		(void)sched_post_task(&process_interrupt);
	}
}

static void process_interrupt(void *arg)
{
	ARG_UNUSED(arg);

	if (!enabled || motion_active) {
		return;
	}

	if (!booted) {
		reset_doci(NULL);
		booted = true;
	}

	if (gpio_pin_get_dt(&doci) > 0) {
		LOG_DBG("Motion detected");
		motion_active = true;
		if (motion_cb != NULL) {
			motion_cb(true);
		}
		(void)timer_post_task_delay(&reset_doci, (timer_tick_t)blind_time_sec *
								 TIMER_TICKS_PER_SEC);
	}
}

static void doci_isr(const struct device *port, struct gpio_callback *cb, gpio_port_pins_t pins)
{
	ARG_UNUSED(port);
	ARG_UNUSED(cb);
	ARG_UNUSED(pins);

	(void)sched_post_task(&process_interrupt);
}

static void configure(void)
{
	booted = false;
	write_config(current_config);
	reset_doci(NULL);
}

int pyd1598_init(pyd1598_callback_t callback)
{
	int ret;

	if (!gpio_is_ready_dt(&serin) || !gpio_is_ready_dt(&doci) ||
	    ((supply.port != NULL) && !gpio_is_ready_dt(&supply))) {
		return -ENODEV;
	}

	motion_cb = callback;
	current_config = build_config(0, 1, 1, 0x18);

	ret = sched_register_task(&process_interrupt);
	if (ret == 0) {
		ret = sched_register_task(&reset_doci);
	}
	if (ret != 0) {
		return ret;
	}

	ret = gpio_pin_configure_dt(&serin, GPIO_OUTPUT_INACTIVE);
	if (ret == 0) {
		ret = gpio_pin_configure_dt(&doci, GPIO_INPUT);
	}
	if ((ret == 0) && (supply.port != NULL)) {
		ret = gpio_pin_configure_dt(&supply, GPIO_OUTPUT_INACTIVE);
	}
	if (ret != 0) {
		return ret;
	}

	gpio_init_callback(&doci_callback, doci_isr, BIT(doci.pin));
	ret = gpio_add_callback_dt(&doci, &doci_callback);
	if (ret == 0) {
		present = true;
	}

	return ret;
}

void pyd1598_set_settings(uint8_t filter_source, uint8_t window_time, uint8_t pulse_counter,
			  uint16_t blind_time, uint8_t threshold)
{
	uint32_t config = build_config(filter_source, window_time, pulse_counter, threshold);

	blind_time_sec = MAX(blind_time, BLIND_TIME_MIN);

	if (config != current_config) {
		current_config = config;
		if (present && enabled) {
			configure();
		}
	}
}

void pyd1598_set_state(bool enable)
{
	if (!present || (enable == enabled)) {
		return;
	}

	enabled = enable;

	if (enable) {
		if (supply.port != NULL) {
			(void)gpio_pin_set_dt(&supply, 1);
		}
		configure();
	} else {
		(void)gpio_pin_interrupt_configure_dt(&doci, GPIO_INT_DISABLE);
		end_motion();
		(void)gpio_pin_configure_dt(&doci, GPIO_INPUT);
		(void)gpio_pin_set_dt(&serin, 0);
		if (supply.port != NULL) {
			(void)gpio_pin_set_dt(&supply, 0);
		}
	}
}

#else /* DT_NODE_EXISTS(PYD1598_NODE) */

int pyd1598_init(pyd1598_callback_t callback)
{
	ARG_UNUSED(callback);

	return -ENODEV;
}

void pyd1598_set_settings(uint8_t filter_source, uint8_t window_time, uint8_t pulse_counter,
			  uint16_t blind_time, uint8_t threshold)
{
	ARG_UNUSED(filter_source);
	ARG_UNUSED(window_time);
	ARG_UNUSED(pulse_counter);
	ARG_UNUSED(blind_time);
	ARG_UNUSED(threshold);
}

void pyd1598_set_state(bool enable)
{
	ARG_UNUSED(enable);
}

#endif /* DT_NODE_EXISTS(PYD1598_NODE) */
