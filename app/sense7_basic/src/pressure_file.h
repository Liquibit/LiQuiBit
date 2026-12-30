/*
 * Copyright (c) 2026 LiQuiBit
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * D7AP files of the pressure sensor: volatile data file 53 and permanent
 * configuration file 63. The functions must be called from the Sub-IoT
 * scheduler thread.
 */

#ifndef SENSE7_PRESSURE_FILE_H_
#define SENSE7_PRESSURE_FILE_H_

#include <stdbool.h>

#define PRESSURE_FILE_ID        53
#define PRESSURE_CONFIG_FILE_ID 63

int pressure_files_initialize(void);
void pressure_file_set_measure_state(bool enable);

#endif /* SENSE7_PRESSURE_FILE_H_ */
