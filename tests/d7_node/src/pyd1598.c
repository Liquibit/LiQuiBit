/*
 * Copyright (c) 2026 LiQuiBit
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/* The motion detector of the PUSH7, with the test in the place of the detector */

#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/gpio/gpio_emul.h>
#include <zephyr/kernel.h>
#include <zephyr/ztest.h>

#include "pyd1598.h"
#include "stack_call.h"

#define BLIND_TIME_SEC 2

static const struct gpio_dt_spec doci = GPIO_DT_SPEC_GET(DT_NODELABEL(pir), doci_gpios);

K_MSGQ_DEFINE(motions, sizeof(bool), 8, 1);

static void motion_callback(bool motion)
{
	(void)k_msgq_put(&motions, &motion, K_NO_WAIT);
}

static void set_doci(int value)
{
	zassert_ok(gpio_emul_input_set(doci.port, doci.pin, value));
}

static void check_motion(bool expected, k_timeout_t timeout)
{
	bool motion;

	zassert_ok(k_msgq_get(&motions, &motion, timeout), "Not reported");
	zassert_equal(motion, expected);
}

static void check_no_motion(void)
{
	bool motion;

	zassert_not_equal(k_msgq_get(&motions, &motion, K_SECONDS(2 * BLIND_TIME_SEC)), 0);
}

static void init(void)
{
	zassert_ok(pyd1598_init(motion_callback));
}

static void enable(void)
{
	pyd1598_set_settings(0, 1, 1, BLIND_TIME_SEC, 0x18);
	pyd1598_set_state(true);
}

static void change_settings(void)
{
	pyd1598_set_settings(0, 1, 1, BLIND_TIME_SEC, 0x20);
}

static void disable(void)
{
	pyd1598_set_state(false);
}

static void detect_motion(void)
{
	set_doci(1);
	check_motion(true, K_MSEC(100));
	/* Cleared by the host */
	set_doci(0);
}

ZTEST(pyd1598, test_motion)
{
	detect_motion();
	check_motion(false, K_MSEC(BLIND_TIME_SEC * MSEC_PER_SEC + 100));
	detect_motion();
	check_motion(false, K_MSEC(BLIND_TIME_SEC * MSEC_PER_SEC + 100));
	check_no_motion();
}

/* DOCI goes high again before its interrupt is enabled, so without an edge */
ZTEST(pyd1598, test_motion_before_interrupt)
{
	set_doci(1);
	check_motion(true, K_MSEC(100));
	check_motion(false, K_MSEC(BLIND_TIME_SEC * MSEC_PER_SEC + 100));
	check_motion(true, K_MSEC(100));
	set_doci(0);
	check_motion(false, K_MSEC(BLIND_TIME_SEC * MSEC_PER_SEC + 100));
	check_no_motion();
}

static void clear_blind_time(void)
{
	pyd1598_set_settings(0, 1, 1, 0, 0x18);
}

/* A detector that keeps DOCI high does not keep the node busy, whatever the blind time */
ZTEST(pyd1598, test_doci_stuck_without_blind_time)
{
	run_on_stack(clear_blind_time);
	set_doci(1);
	k_sleep(K_MSEC(2500));
	/* Three detections, and the end of two of them */
	zassert_equal(k_msgq_num_used_get(&motions), 5U);
}

/* Whatever ends the blind time, the end of the motion is reported once */
ZTEST(pyd1598, test_motion_cut_short)
{
	detect_motion();
	run_on_stack(change_settings);
	check_motion(false, K_NO_WAIT);
	check_no_motion();

	detect_motion();
	run_on_stack(disable);
	check_motion(false, K_NO_WAIT);
	check_no_motion();
}

static void *pyd1598_setup(void)
{
	run_on_stack(init);

	return NULL;
}

static void pyd1598_before(void *fixture)
{
	ARG_UNUSED(fixture);

	run_on_stack(enable);
	k_msgq_purge(&motions);
}

static void pyd1598_after(void *fixture)
{
	ARG_UNUSED(fixture);

	set_doci(0);
	run_on_stack(disable);
}

ZTEST_SUITE(pyd1598, NULL, pyd1598_setup, pyd1598_before, pyd1598_after, NULL);
