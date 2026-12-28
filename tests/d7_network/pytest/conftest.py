# Copyright (c) 2026 LiQuiBit
# SPDX-License-Identifier: Apache-2.0

import os
import sys
from pathlib import Path

# Helpers running Sub-IoT native_sim nodes, from the tests of the Sub-IoT module
sys.path.insert(0, str(Path(os.environ['ZEPHYR_BASE']) / 'scripts'))
import zephyr_module  # noqa: E402

sub_iot = next(
    module
    for module in zephyr_module.parse_modules(os.environ['ZEPHYR_BASE'])
    if module.meta['name'] == 'sub-iot'
)
sys.path.insert(0, str(Path(sub_iot.project) / 'zephyr' / 'tests' / 'd7ap_air' / 'pytest'))

from sub_iot_node import build_dirs, pytest_runtest_makereport, start_node  # noqa: E402

__all__ = ['build_dirs', 'pytest_runtest_makereport', 'start_node']
