# Copyright (c) 2026 LiQuiBit
# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.28.0)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(d7_node_test)

set(push7_button_dir ${CMAKE_CURRENT_SOURCE_DIR}/../../app/push7_button/src)

target_sources(app PRIVATE
  src/main.c
  src/pyd1598.c
  ${push7_button_dir}/pyd1598.c
)
target_include_directories(app PRIVATE
  ${push7_button_dir}
  # Channel classes, in phy.h
  ${ZEPHYR_SUB_IOT_MODULE_DIR}/stack/modules/d7ap
)

# The test counts the resets and the writes of files, makes writes fail, and acknowledges files
target_link_options(app PUBLIC
  -Wl,--wrap=hw_reset
  -Wl,--wrap=d7ap_fs_write_file
  -Wl,--wrap=network_manager_init
)
