# Copyright (c) 2026 LiQuiBit
# SPDX-License-Identifier: Apache-2.0

zephyr_include_directories(${CMAKE_CURRENT_LIST_DIR}/../../include)

zephyr_library()
zephyr_library_link_libraries(SUB_IOT)

zephyr_library_sources(
  battery.c
  button_file.c
  buttons.c
  d7_file.c
  device_state_file.c
  little_queue.c
  network_manager.c
  sensor_work.c
  state_machine_file.c
  status_led.c
)
