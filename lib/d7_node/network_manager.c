/*
 * Copyright (c) 2026 LiQuiBit
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <errno.h>

#include <zephyr/logging/log.h>
#include <zephyr/sys/util.h>

#include <liquibit/d7_file.h>
#include <liquibit/network_manager.h>

#include "alp.h"
#include "alp_layer.h"
#include "d7ap.h"
#include "d7ap_fs.h"
#include "dae.h"
#include "hwsystem.h"
#include "phy.h"
#include "scheduler.h"
#include "timer.h"

LOG_MODULE_DECLARE(liquibit, CONFIG_LIQUIBIT_LOG_LEVEL);

#define MS_TO_TICKS(ms) ((timer_tick_t)(((uint64_t)(ms) * TIMER_TICKS_PER_SEC) / 1000U))

/* A restarted interface which does not complete this many transmissions either needs a reset */
#define NETWORK_TIMEOUTS_MAX 3U

static enum network_manager_state network_state = NETWORK_MANAGER_IDLE;
static alp_init_args_t alp_init_args;
static network_manager_callback_t transmit_completed_cb;
static uint8_t acked_messages;
static uint8_t nacked_messages;
static uint8_t active_tag_id;
/* Timeouts since a transmission completed, acknowledged or not */
static uint8_t timeouts;

/* D7 interface configuration used to send the ALP commands */
static alp_interface_config_d7ap_t itf_config = {
	.itf_id = ALP_ITF_ID_D7ASP,
	.d7ap_session_config = {
		.qos = {
			/* Broadcast first, then unicast to the closest gateway */
			.qos_resp_mode = SESSION_RESP_MODE_PREFERRED,
			.qos_retry_mode = SESSION_RETRY_MODE_NO,
		},
		/* No dormant session: the data is sent right away */
		.dormant_timeout = 0,
		.addressee = {
			.ctrl = {
				/* AES counter mode encryption */
				.nls_method = AES_CTR,
				/* Broadcast, with the expected number of receivers as ID */
				.id_type = ID_TYPE_NBID,
			},
			/* First subprofile of access profile 0 */
			.access_class = 0x01,
			.id = {3},
		},
	},
};

static void network_timeout_task(void *arg);

/* A gateway has up to 32 s to answer a LoRa broadcast, far less in the other channel classes */
static timer_tick_t network_timeout(void)
{
	uint8_t specifier = itf_config.d7ap_session_config.addressee.access_specifier;
	dae_access_profile_t access_profile;

	if ((d7ap_fs_read_access_class(specifier, &access_profile) == 0) &&
	    (access_profile.channel_header.ch_class == PHY_CLASS_LORA)) {
		return MS_TO_TICKS(CONFIG_LIQUIBIT_NETWORK_TIMEOUT_LORA_MS);
	}

	return MS_TO_TICKS(CONFIG_LIQUIBIT_NETWORK_TIMEOUT_MS);
}

static void transmit_completed(bool success)
{
	timer_cancel_task(&network_timeout_task);
	network_state = NETWORK_MANAGER_READY;

	if (success) {
		acked_messages++;
	} else {
		nacked_messages++;
	}

	if (transmit_completed_cb != NULL) {
		transmit_completed_cb(success);
	}
}

static void network_timeout_task(void *arg)
{
	ARG_UNUSED(arg);

	LOG_WRN("Transmission timed out");

	timeouts++;
	if (timeouts >= NETWORK_TIMEOUTS_MAX) {
		LOG_ERR("%u transmissions timed out, restarting", timeouts);
		hw_reset();
	}

	/*
	 * Abort the pending commands and restart the interface. The stop and start actions of ALP
	 * would do so through the interface control file: a reset between both leaves the
	 * interface stopped, for good.
	 */
	alp_layer_free_commands();
	alp_layer_restart_interface();

	transmit_completed(false);
}

static void on_alp_command_completed_cb(uint8_t tag_id, bool success)
{
	/* Only the commands of the network manager are of interest */
	if ((network_state != NETWORK_MANAGER_TRANSMITTING) || (active_tag_id != tag_id)) {
		return;
	}

	if (success) {
		LOG_DBG("Command %u completed", tag_id);
	} else {
		LOG_DBG("Command %u failed, no acknowledgement", tag_id);
	}

	timeouts = 0U;
	transmit_completed(success);
}

static void on_alp_command_result_cb(alp_command_t *alp_command,
				     alp_interface_status_t *origin_itf_status)
{
	ARG_UNUSED(alp_command);

	if ((origin_itf_status != NULL) && (origin_itf_status->itf_id == ALP_ITF_ID_D7ASP) &&
	    (origin_itf_status->len > 0U)) {
		d7ap_session_result_t *d7_result =
			(d7ap_session_result_t *)origin_itf_status->itf_status;

		LOG_DBG("Response received, link budget %u dB", d7_result->link_budget);
	}
}

int network_manager_transmit_file(uint8_t file_id, uint32_t offset, uint32_t length,
				  uint8_t *data)
{
	alp_command_t *command;

	if (network_state != NETWORK_MANAGER_READY) {
		return -EBUSY;
	}

	/*
	 * Unsolicited message: a return file data action without a preceding
	 * read request, forwarded to the D7 interface. The command is freed by
	 * the ALP layer when it completes.
	 */
	command = alp_layer_command_alloc(true, true);
	if (command == NULL) {
		return -ENOMEM;
	}

	if (!alp_append_forward_action(command, (alp_interface_config_t *)&itf_config,
				       sizeof(itf_config)) ||
	    !alp_append_return_file_data_action(command, file_id, offset, length, data)) {
		(void)alp_layer_command_free(command);
		return -ENOMEM;
	}

	active_tag_id = command->tag_id;
	network_state = NETWORK_MANAGER_TRANSMITTING;
	(void)timer_post_task_delay(&network_timeout_task, network_timeout());
	(void)alp_layer_process(command);

	return 0;
}

void network_manager_get_quality(uint8_t *acks, uint8_t *nacks)
{
	if (acks != NULL) {
		*acks = acked_messages;
	}

	if (nacks != NULL) {
		*nacks = nacked_messages;
	}
}

enum network_manager_state network_manager_get_state(void)
{
	return network_state;
}

/*
 * A stopped interface stays stopped after a reset. That is meant for a modem, of which the host can
 * start it again over the serial port. Nobody can reach a node to do so: it starts at every boot.
 */
static void start_stopped_interface(void)
{
	uint8_t action;

	if ((d7_file_read(USER_FILE_ALP_CTRL_FILE_ID, &action, sizeof(action)) != 0) ||
	    (action != ITF_STOP)) {
		return;
	}

	LOG_WRN("Interface was stopped, starting it");
	action = ITF_START;
	/* The ALP layer starts the interface when the file is written */
	(void)d7_file_write(USER_FILE_ALP_CTRL_FILE_ID, &action, sizeof(action));
}

void network_manager_init(network_manager_callback_t callback)
{
	alp_init_args.alp_command_completed_cb = &on_alp_command_completed_cb;
	alp_init_args.alp_command_result_cb = &on_alp_command_result_cb;
	alp_layer_init(&alp_init_args, false);
	start_stopped_interface();

	transmit_completed_cb = callback;
	(void)sched_register_task(&network_timeout_task);

	network_state = NETWORK_MANAGER_READY;
}

void network_manager_set_tx_power(uint8_t tx_power)
{
	dae_access_profile_t access_profile;

	/* All messages are sent with access profile 0 (file 0x20), the power is its EIRP */
	if (d7ap_fs_read_access_class(0, &access_profile) != 0) {
		LOG_ERR("Cannot read access profile 0");
		return;
	}

	access_profile.subbands[0].eirp = (int8_t)tx_power;
	if (d7ap_fs_write_access_class(0, &access_profile) != 0) {
		LOG_ERR("Cannot write access profile 0");
	}
}
