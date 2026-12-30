# Copyright (c) 2026 LiQuiBit
# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.28.0)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(d7_node_test)

target_sources(app PRIVATE
  src/main.c
)
target_include_directories(app PRIVATE
  # Channel classes, in phy.h
  ${ZEPHYR_SUB_IOT_MODULE_DIR}/stack/modules/d7ap
)

# The test counts the resets and the writes of files, and makes writes fail
target_link_options(app PUBLIC -Wl,--wrap=hw_reset -Wl,--wrap=d7ap_fs_write_file)
