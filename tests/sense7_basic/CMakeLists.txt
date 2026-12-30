# Copyright (c) 2026 LiQuiBit
# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.28.0)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(sense7_basic_test)

set(sense7_basic_dir ${CMAKE_CURRENT_SOURCE_DIR}/../../app/sense7_basic/src)

target_sources(app PRIVATE
  src/main.c
  ${sense7_basic_dir}/pressure_file.c
  ${sense7_basic_dir}/sensors.c
  ${sense7_basic_dir}/sensors_emul.c
)
target_include_directories(app PRIVATE ${sense7_basic_dir})
