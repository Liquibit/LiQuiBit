/*
 * Copyright (c) 2026 LiQuiBit
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * The node framework on the emulated SX1276, without a gateway: a node must keep transmitting and
 * measuring whatever goes wrong, as nobody can help it.
 */

#include <errno.h>
#include <string.h>

#include <zephyr/drivers/emul.h>
#include <zephyr/drivers/lora/sx127x_emul.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/ztest.h>

#include <liquibit/d7_file.h>
#include <liquibit/device_state_file.h>
#include <liquibit/little_queue.h>
#include <liquibit/network_manager.h>

#include "alp_layer.h"
#include "bootstrap.h"
#include "d7ap_fs.h"
#include "fs.h"
#include "phy.h"
#include "scheduler.h"
#include "stack_call.h"
#include "timer.h"

/* Module of the sources of the PUSH7 application */
LOG_MODULE_REGISTER(push7_button, LOG_LEVEL_INF);

#define TIMEOUT      K_SECONDS(5)
#define DATA_FILE_ID 0x4FU

static K_SEM_DEFINE(stack_ready, 0, 1);
static K_SEM_DEFINE(call_done, 0, 1);
static K_SEM_DEFINE(frame_sent, 0, K_SEM_MAX_LIMIT);

static const struct emul *const radio_emul = EMUL_DT_GET(DT_ALIAS(lora0));

static int reset_count;
static int write_count[UINT8_MAX + 1];
/* File of which the next write fails, 0: none */
static uint8_t failing_file_id;

void __wrap_hw_reset(void);
int __real_d7ap_fs_write_file(uint8_t file_id, uint32_t offset, const uint8_t *buffer,
			      uint32_t length, authentication_t auth);
int __wrap_d7ap_fs_write_file(uint8_t file_id, uint32_t offset, const uint8_t *buffer,
			      uint32_t length, authentication_t auth);

void __real_network_manager_init(network_manager_callback_t callback);
void __wrap_network_manager_init(network_manager_callback_t callback);

/* Callback of the queue for the end of a transmission */
static network_manager_callback_t transmit_completed;

void __wrap_network_manager_init(network_manager_callback_t callback)
{
	transmit_completed = callback;
	__real_network_manager_init(callback);
}

void __wrap_hw_reset(void)
{
	reset_count++;
}

int __wrap_d7ap_fs_write_file(uint8_t file_id, uint32_t offset, const uint8_t *buffer,
			      uint32_t length, authentication_t auth)
{
	write_count[file_id]++;
	if ((failing_file_id != 0U) && (file_id == failing_file_id)) {
		failing_file_id = 0U;
		return -EFAULT;
	}

	return __real_d7ap_fs_write_file(file_id, offset, buffer, length, auth);
}

static void stack_call_task(void *arg)
{
	void (*fn)(void) = *(void (**)(void))arg;

	fn();
	k_sem_give(&call_done);
}

void run_on_stack(void (*fn)(void))
{
	static void (*call)(void);

	call = fn;
	zassert_equal(sched_post_task_prio(&stack_call_task, MAX_PRIORITY, &call), SUCCESS);
	zassert_ok(k_sem_take(&call_done, TIMEOUT), "Stack call timed out");
}

static void air_transmitted(const struct emul *target, uint32_t freq_hz, uint32_t bitrate,
			    const uint8_t *data, size_t len, bool end, void *user_data)
{
	ARG_UNUSED(target);
	ARG_UNUSED(freq_hz);
	ARG_UNUSED(bitrate);
	ARG_UNUSED(data);
	ARG_UNUSED(len);
	ARG_UNUSED(user_data);

	if (end) {
		k_sem_give(&frame_sent);
	}
}

static void lora_air_transmitted(const struct emul *target, uint32_t freq_hz,
				 const struct sx127x_emul_lora_params *params, const uint8_t *data,
				 size_t len, void *user_data)
{
	ARG_UNUSED(target);
	ARG_UNUSED(freq_hz);
	ARG_UNUSED(params);
	ARG_UNUSED(data);
	ARG_UNUSED(len);
	ARG_UNUSED(user_data);

	k_sem_give(&frame_sent);
}

static uint8_t control_action(void)
{
	uint8_t action = 0xFF;

	(void)d7_file_read(USER_FILE_ALP_CTRL_FILE_ID, &action, sizeof(action));

	return action;
}

/* The node starts with an interface which was stopped before the reset */
void bootstrap(void *arg)
{
	uint8_t stop = ITF_STOP;

	ARG_UNUSED(arg);

	d7ap_fs_init();
	(void)d7_file_write(USER_FILE_ALP_CTRL_FILE_ID, &stop, sizeof(stop));

	little_queue_init();
	(void)device_state_files_initialize();

	(void)sched_register_task(&stack_call_task);
	k_sem_give(&stack_ready);
}

static void queue_file(void)
{
	const uint8_t data = 1U;

	(void)little_queue_add_file(DATA_FILE_ID, &data, sizeof(data));
}

/* No other device answers: acknowledge a file before it is sent, as when a gateway is in reach */
static void acknowledge_file(void)
{
	queue_file();
	transmit_completed(true);
}

static void fill_queue(void)
{
	const uint8_t data = 1U;

	while (little_queue_add_file(DATA_FILE_ID, &data, sizeof(data)) == 0) {
	}
}

/* Wait until the queue is empty, each of its files is tried a number of times */
static void wait_queue_empty(void)
{
	while (k_sem_take(&frame_sent, K_SECONDS(15)) == 0) {
	}
	zassert_equal(network_manager_get_state(), NETWORK_MANAGER_READY);
}

static uint8_t transmissions(void)
{
	uint8_t acks;
	uint8_t nacks;

	network_manager_get_quality(&acks, &nacks);

	return acks + nacks;
}

ZTEST(d7_node, test_stopped_interface_starts_at_boot)
{
	zassert_equal(control_action(), ITF_START);

	run_on_stack(queue_file);
	zassert_ok(k_sem_take(&frame_sent, TIMEOUT), "Nothing sent");
}

static void take_commands(void)
{
	while (alp_layer_command_alloc(false, false) != NULL) {
	}
}

/* Files are sent once a command is free, also when no file is added anymore */
ZTEST(d7_node, test_queue_without_free_command)
{
	run_on_stack(take_commands);
	run_on_stack(queue_file);
	zassert_not_equal(k_sem_take(&frame_sent, K_SECONDS(3)), 0);

	run_on_stack(alp_layer_free_commands);
	zassert_ok(k_sem_take(&frame_sent, TIMEOUT), "Queue does not go on");
}

/* The same with a full queue, which takes no file anymore */
ZTEST(d7_node, test_full_queue_without_free_command)
{
	run_on_stack(take_commands);
	run_on_stack(fill_queue);
	zassert_not_equal(k_sem_take(&frame_sent, K_SECONDS(3)), 0);

	run_on_stack(alp_layer_free_commands);
	run_on_stack(fill_queue);
	zassert_ok(k_sem_take(&frame_sent, TIMEOUT), "Queue does not go on");
}

/* Send a file of which the completion gets lost */
static void lose_completion(void)
{
	zassert_ok(k_sem_take(&frame_sent, TIMEOUT), "Nothing sent");
	run_on_stack(alp_layer_free_commands);
	/* The stack ends its session, then the timeout starts another attempt */
	k_sleep(K_MSEC(CONFIG_LIQUIBIT_NETWORK_TIMEOUT_MS / 2));
	k_sem_reset(&frame_sent);
	k_sleep(K_MSEC(CONFIG_LIQUIBIT_NETWORK_TIMEOUT_MS / 2));
}

/*
 * A transmission which does not complete restarts the interface, without a moment in which the
 * control file says that it is stopped. When that does not help, the node is reset.
 */
ZTEST(d7_node, test_transmission_timeout)
{
	uint8_t count = transmissions();

	run_on_stack(queue_file);
	lose_completion();
	zassert_equal((uint8_t)(transmissions() - count), 1U);
	zassert_equal(write_count[USER_FILE_ALP_CTRL_FILE_ID], 0);
	zassert_equal(control_action(), ITF_START);
	zassert_equal(reset_count, 0);

	lose_completion();
	zassert_equal(reset_count, 0);
	lose_completion();
	zassert_equal(reset_count, 1);
}

/* Spreading factor of the LoRa class in the factory settings file */
#define LORA_SF_OFFSET 52U

/* Channel class of access profile 0, and spreading factor */
static uint8_t channel_class;
static uint8_t lora_sf;

static void set_channel_class(void)
{
	dae_access_profile_t access_profile;

	zassert_ok(d7ap_fs_read_access_class(0, &access_profile));
	access_profile.channel_header.ch_class = channel_class;
	zassert_ok(d7ap_fs_write_access_class(0, &access_profile));
	zassert_ok(d7ap_fs_write_file(D7A_FILE_FACTORY_SETTINGS_FILE_ID, LORA_SF_OFFSET, &lora_sf,
				      sizeof(lora_sf), ROOT_AUTH));
}

static void use_channel_class(uint8_t new_class, uint8_t new_sf)
{
	channel_class = new_class;
	lora_sf = new_sf;
	run_on_stack(set_channel_class);
}

/* Wait for a number of transmissions to end, and return how long that took */
static int64_t wait_transmissions(uint8_t count)
{
	uint8_t before = transmissions();
	int64_t start = k_uptime_get();

	while ((uint8_t)(transmissions() - before) < count) {
		zassert_true((k_uptime_get() - start) < (count * 100 * MSEC_PER_SEC),
			     "Transmission does not end");
		k_sleep(K_MSEC(100));
	}

	return k_uptime_get() - start;
}

/*
 * A broadcast with a spreading factor of 12 waits for answers for more than 20 s: that is no fault,
 * and does not reset the node.
 */
ZTEST(d7_node, test_slow_lora_exchange)
{
	const uint8_t attempts = 1U + CONFIG_LIQUIBIT_QUEUE_MAX_RETRIES;

	use_channel_class(PHY_CLASS_LORA, 12U);
	run_on_stack(queue_file);
	zassert_true(wait_transmissions(attempts) > (attempts * CONFIG_LIQUIBIT_NETWORK_TIMEOUT_MS),
		     "Not slower than the timeout of the other classes");
	zassert_equal(k_sem_count_get(&frame_sent), attempts);
	zassert_equal(reset_count, 0, "Reset during normal operation");
}

/* A completion which gets lost is found with LoRa too, only later */
ZTEST(d7_node, test_lora_transmission_timeout)
{
	uint8_t count = transmissions();

	use_channel_class(PHY_CLASS_LORA, 12U);
	run_on_stack(queue_file);
	zassert_ok(k_sem_take(&frame_sent, K_SECONDS(15)), "Nothing sent");
	run_on_stack(alp_layer_free_commands);

	k_sleep(K_MSEC(CONFIG_LIQUIBIT_NETWORK_TIMEOUT_LORA_MS - (10 * MSEC_PER_SEC)));
	zassert_equal((uint8_t)(transmissions() - count), 0U, "Timeout too early");
	k_sleep(K_SECONDS(10));
	zassert_equal((uint8_t)(transmissions() - count), 1U, "No timeout");
	zassert_equal(reset_count, 0);

	/* The next attempts complete */
	(void)wait_transmissions(CONFIG_LIQUIBIT_QUEUE_MAX_RETRIES);
	zassert_equal(reset_count, 0);
}

/*
 * Without a gateway, the first file is tried several times, the next ones only twice. The attempts
 * come at random times, or two nodes which collide would do so each time.
 */
ZTEST(d7_node, test_attempts_without_gateway)
{
	int64_t intervals[CONFIG_LIQUIBIT_QUEUE_MAX_RETRIES];
	int64_t longest = 0;
	int64_t shortest = INT64_MAX;

	run_on_stack(queue_file);
	zassert_ok(k_sem_take(&frame_sent, TIMEOUT), "Nothing sent");
	ARRAY_FOR_EACH(intervals, i) {
		intervals[i] = k_uptime_get();
		zassert_ok(k_sem_take(&frame_sent, TIMEOUT), "Only %zu attempts", i + 1);
		intervals[i] = k_uptime_get() - intervals[i];
		longest = MAX(longest, intervals[i]);
		shortest = MIN(shortest, intervals[i]);
	}
	zassert_true((longest - shortest) > (MSEC_PER_SEC / 4), "Retries after %lld to %lld ms",
		     shortest, longest);
	zassert_not_equal(k_sem_take(&frame_sent, TIMEOUT), 0, "Too many attempts");

	for (int i = 0; i < 2; i++) {
		run_on_stack(queue_file);
		zassert_ok(k_sem_take(&frame_sent, TIMEOUT));
		zassert_ok(k_sem_take(&frame_sent, TIMEOUT), "No retry");
		zassert_not_equal(k_sem_take(&frame_sent, TIMEOUT), 0, "Too many attempts");
	}

	/* The gateway is back */
	run_on_stack(acknowledge_file);
	run_on_stack(queue_file);
	(void)wait_transmissions(1U + CONFIG_LIQUIBIT_QUEUE_MAX_RETRIES);
}

/* The node restarts when files are dropped for days, not when one fails after days without files */
ZTEST(d7_node, test_restart_after_days_of_failures)
{
	k_sleep(K_HOURS(25));
	run_on_stack(queue_file);
	wait_queue_empty();
	zassert_equal(reset_count, 0);

	k_sleep(K_HOURS(23));
	run_on_stack(queue_file);
	wait_queue_empty();
	zassert_equal(reset_count, 0);

	k_sleep(K_HOURS(1));
	run_on_stack(queue_file);
	wait_queue_empty();
	zassert_equal(reset_count, 1);

	/* An acknowledged file starts the time again */
	run_on_stack(acknowledge_file);
	run_on_stack(queue_file);
	wait_queue_empty();
	zassert_equal(reset_count, 1);
}

static void enable_state(void)
{
	device_state_file_set_measure_state(true);
	device_state_file_set_enabled(true);
	device_state_file_set_interval(1U);
}

static void disable_state(void)
{
	device_state_file_set_enabled(false);
}

/* A sensor disabled during a measurement does not measure again */
ZTEST(d7_node, test_disabled_during_measurement)
{
	run_on_stack(enable_state);
	run_on_stack(disable_state);
	k_sleep(K_SECONDS(2));
	write_count[DEVICE_STATE_FILE_ID] = 0;

	/* The end of a measurement which started before the sensor was disabled */
	run_on_stack(device_state_file_execute_measurement);
	k_sleep(K_SECONDS(5));
	zassert_equal(write_count[DEVICE_STATE_FILE_ID], 1);
}

/* A failed write of the data file does not end the periodic measurements */
ZTEST(d7_node, test_failed_write)
{
	failing_file_id = DEVICE_STATE_FILE_ID;
	run_on_stack(enable_state);
	k_sleep(K_SECONDS(5));
	run_on_stack(disable_state);
	zassert_equal(failing_file_id, 0U, "Not measured");
	zassert_true(write_count[DEVICE_STATE_FILE_ID] >= 3);
}

/* The timer takes longer delays for the past */
ZTEST(d7_node, test_interval)
{
	zassert_equal(d7_file_interval_ticks(1U), TIMER_TICKS_PER_SEC);
	zassert_equal(d7_file_interval_ticks(INT32_MAX / TIMER_TICKS_PER_SEC),
		      (INT32_MAX / TIMER_TICKS_PER_SEC) * TIMER_TICKS_PER_SEC);
	zassert_equal(d7_file_interval_ticks((INT32_MAX / TIMER_TICKS_PER_SEC) + 1U), INT32_MAX);
	zassert_equal(d7_file_interval_ticks(UINT32_MAX), INT32_MAX);
}

static void *d7_node_setup(void)
{
	zassert_ok(k_sem_take(&stack_ready, K_SECONDS(10)), "Stack not started");
	zassert_not_null(fs_file_stat(DEVICE_STATE_FILE_ID), "Data file not created");
	sx127x_emul_set_tx_callback(radio_emul, air_transmitted, NULL);
	sx127x_emul_set_lora_tx_callback(radio_emul, lora_air_transmitted, NULL);

	return NULL;
}

static void d7_node_before(void *fixture)
{
	ARG_UNUSED(fixture);

	run_on_stack(acknowledge_file);
	k_sem_reset(&frame_sent);
	memset(write_count, 0, sizeof(write_count));
	reset_count = 0;
}

static void d7_node_after(void *fixture)
{
	ARG_UNUSED(fixture);

	wait_queue_empty();
	use_channel_class(PHY_CLASS_LO_RATE, 9U);
}

ZTEST_SUITE(d7_node, NULL, d7_node_setup, d7_node_before, d7_node_after, NULL);
