# Copyright (c) 2026 LiQuiBit
# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.28.0)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(gateway)

# The gateway sample of the Sub-IoT module, for the LiQuiBit boards
target_sources(app PRIVATE ${ZEPHYR_SUB_IOT_MODULE_DIR}/zephyr/samples/gateway/src/main.c)
