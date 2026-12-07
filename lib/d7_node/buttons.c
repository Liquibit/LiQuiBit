/*
 * Copyright (c) 2026 LiQuiBit
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * The input subsystem reports debounced gpio-keys events on the system work
 * queue (or the input thread). They are queued and handled by a Sub-IoT task,
 * which keeps track of the state of all buttons.
 */

#include <errno.h>

#include <zephyr/devicetree.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/input/input.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/util.h>

#include <liquibit/buttons.h>

#include "scheduler.h"

LOG_MODULE_DECLARE(liquibit, CONFIG_LIQUIBIT_LOG_LEVEL);

#define BUTTON_NODE(n) DT_ALIAS(sw##n)

#define BUTTON_DEFINE(n)                                                                           \
	IF_ENABLED(DT_NODE_HAS_STATUS_OKAY(BUTTON_NODE(n)),                                        \
		   ({                                                                              \
			   .gpio = GPIO_DT_SPEC_GET(BUTTON_NODE(n), gpios),                        \
			   .code = DT_PROP(BUTTON_NODE(n), zephyr_code),                           \
		   },))

struct button {
	struct gpio_dt_spec gpio;
	uint16_t code;
};

struct button_event {
	uint8_t index;
	uint8_t pressed;
};

static const struct button buttons[] = {
	BUTTON_DEFINE(0) BUTTON_DEFINE(1) BUTTON_DEFINE(2)
};

BUILD_ASSERT(ARRAY_SIZE(buttons) <= BUTTONS_MAX, "Too many buttons");

K_MSGQ_DEFINE(button_events, sizeof(struct button_event), 8, 1);

static buttons_callback_t event_callback;
static uint8_t buttons_state;
static uint8_t booted_state;
static atomic_t initialized;

static void button_task(void *arg)
{
	struct button_event event;

	ARG_UNUSED(arg);

	while (k_msgq_get(&button_events, &event, K_NO_WAIT) == 0) {
		uint8_t mask = BIT(event.index);
		bool was_pressed = ((buttons_state & mask) != 0U);

		/* Ignore events that do not change the state */
		if (was_pressed == (event.pressed != 0U)) {
			continue;
		}

		buttons_state ^= mask;

		if (event_callback != NULL) {
			event_callback(event.index, event.pressed != 0U, buttons_state);
		}
	}
}

static void input_cb(struct input_event *evt, void *user_data)
{
	struct button_event event;

	ARG_UNUSED(user_data);

	if ((evt->type != INPUT_EV_KEY) || !atomic_get(&initialized)) {
		return;
	}

	for (size_t i = 0; i < ARRAY_SIZE(buttons); i++) {
		if (buttons[i].code != evt->code) {
			continue;
		}

		event.index = i;
		event.pressed = (evt->value != 0) ? 1U : 0U;

		if (k_msgq_put(&button_events, &event, K_NO_WAIT) != 0) {
			LOG_WRN("Button event dropped");
			return;
		}

		(void)sched_post_task(&button_task);
		return;
	}
}

INPUT_CALLBACK_DEFINE(NULL, input_cb, NULL);

int buttons_init(buttons_callback_t callback)
{
	int ret;

	event_callback = callback;

	ret = sched_register_task(&button_task);
	if (ret != 0) {
		return ret;
	}

	buttons_state = 0U;
	for (size_t i = 0; i < ARRAY_SIZE(buttons); i++) {
		if (!gpio_is_ready_dt(&buttons[i].gpio)) {
			return -ENODEV;
		}

		ret = gpio_pin_get_dt(&buttons[i].gpio);
		if (ret < 0) {
			return ret;
		}

		if (ret > 0) {
			buttons_state |= BIT(i);
		}
	}

	booted_state = buttons_state;
	atomic_set(&initialized, 1);

	return 0;
}

uint8_t buttons_get_booted_state(void)
{
	return booted_state;
}
