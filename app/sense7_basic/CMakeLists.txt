# Copyright (c) 2026 LiQuiBit
# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.28.0)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(sense7_basic)

target_sources(app PRIVATE
  src/main.c
  src/pressure_file.c
  src/sensors.c
)
# The sensors on native_sim
target_sources_ifdef(CONFIG_I2C_EMUL app PRIVATE src/sensors_emul.c)
