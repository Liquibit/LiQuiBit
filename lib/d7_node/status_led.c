/*
 * Copyright (c) 2026 LiQuiBit
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <zephyr/devicetree.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/init.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/atomic.h>

#include <liquibit/status_led.h>

#define LED_NODE DT_ALIAS(led0)

#if DT_NODE_HAS_STATUS_OKAY(LED_NODE)

#define FLASH_ON_TIME  K_MSEC(100)
#define FLASH_OFF_TIME K_MSEC(200)

static const struct gpio_dt_spec led = GPIO_DT_SPEC_GET(LED_NODE, gpios);

/* Number of LED transitions left in the running sequence */
static atomic_t transitions;

static void flash_handler(struct k_work *work);

static K_WORK_DELAYABLE_DEFINE(flash_work, flash_handler);

static void flash_handler(struct k_work *work)
{
	atomic_val_t left = atomic_get(&transitions);
	bool on;

	ARG_UNUSED(work);

	if (left <= 0) {
		return;
	}

	/* An even number of transitions left means the LED is off */
	on = ((left % 2) == 0);
	(void)gpio_pin_set_dt(&led, on ? 1 : 0);

	if (atomic_dec(&transitions) > 1) {
		(void)k_work_schedule(&flash_work, on ? FLASH_ON_TIME : FLASH_OFF_TIME);
	}
}

void status_led_flash(uint8_t count)
{
	if (count == 0U) {
		return;
	}

	if (!atomic_cas(&transitions, 0, 2 * (atomic_val_t)count)) {
		return;
	}

	(void)k_work_schedule(&flash_work, K_NO_WAIT);
}

static int status_led_init(void)
{
	if (!gpio_is_ready_dt(&led)) {
		return -ENODEV;
	}

	return gpio_pin_configure_dt(&led, GPIO_OUTPUT_INACTIVE);
}

SYS_INIT(status_led_init, APPLICATION, CONFIG_APPLICATION_INIT_PRIORITY);

#else

void status_led_flash(uint8_t count)
{
	ARG_UNUSED(count);
}

#endif /* DT_NODE_HAS_STATUS_OKAY(LED_NODE) */
