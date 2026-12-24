/*
 * Copyright (c) 2026 LiQuiBit
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/**
 * @file
 * @brief Transmission of D7AP files to the gateways.
 *
 * Files are pushed as unsolicited ALP return file data actions, on access
 * class 0x01, with network layer security (AES-CTR) and the preferred
 * response mode. These functions must be called from the Sub-IoT scheduler
 * thread.
 */

#ifndef LIQUIBIT_NETWORK_MANAGER_H_
#define LIQUIBIT_NETWORK_MANAGER_H_

#include <stdbool.h>
#include <stdint.h>

/** State of the network manager */
enum network_manager_state {
	NETWORK_MANAGER_IDLE = 0,
	NETWORK_MANAGER_READY = 1,
	NETWORK_MANAGER_TRANSMITTING = 2,
};

/**
 * @brief Transmission completion callback.
 *
 * @param success True if a gateway acknowledged the file.
 */
typedef void (*network_manager_callback_t)(bool success);

/**
 * @brief Initialize the ALP layer and the network manager.
 *
 * @param callback Function called when a transmission completes.
 */
void network_manager_init(network_manager_callback_t callback);

/**
 * @brief Transmit file data.
 *
 * @param file_id File identifier.
 * @param offset Offset of the data in the file.
 * @param length Length of the data.
 * @param data File data.
 *
 * @return 0 on success, -EBUSY if a transmission is ongoing, -ENOMEM if no
 *         ALP command could be allocated.
 */
int network_manager_transmit_file(uint8_t file_id, uint32_t offset, uint32_t length,
				  uint8_t *data);

/**
 * @brief Get the transmission statistics.
 *
 * @param acks Number of acknowledged transmissions.
 * @param nacks Number of failed transmissions.
 */
void network_manager_get_quality(uint8_t *acks, uint8_t *nacks);

/**
 * @brief Get the state of the network manager.
 *
 * @return Current state.
 */
enum network_manager_state network_manager_get_state(void);

/**
 * @brief Set the transmission power.
 *
 * Changes the EIRP of the first sub-band of access profile 0.
 *
 * @param tx_power Power in dBm.
 */
void network_manager_set_tx_power(uint8_t tx_power);

#endif /* LIQUIBIT_NETWORK_MANAGER_H_ */
