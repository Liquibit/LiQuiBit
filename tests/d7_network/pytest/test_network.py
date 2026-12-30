# Copyright (c) 2026 LiQuiBit
# SPDX-License-Identifier: Apache-2.0

"""LINK7, PUSH7 and SENSE7 nodes report to a DASH7 gateway.

The nodes are native_sim processes sharing the emulated radio channel.
The buttons of the LINK7 and the PUSH7 are pressed with the input shell on their first
UART, and the gateway forwards the received files to its host on its second
UART.
"""

import logging
import os
import re
import select
import struct
import termios
import threading
import tty
from pathlib import Path

from sub_iot_node import (
    ALP_ITF_ID_D7ASP,
    ALP_OP_RETURN_FILE_DATA,
    ALP_OP_STATUS,
    ANSI_ESCAPE,
    FRAME_TYPE_ALP_DATA,
    Frame,
    Node,
    find_free_udp_ports,
    parse_alp,
)

logger = logging.getLogger(__name__)

GATEWAY = 'sample.modules.sub_iot.gateway'
LINK7 = 'liquibit.link7_basic'
PUSH7 = 'liquibit.push7_button'
SENSE7 = 'liquibit.sense7_basic'

# Button file of the LiQuiBit nodes: button ID, pressed, state of all buttons
BUTTON_FILE_ID = 51

# Pressure file of the SENSE7: polls of the sensor, temperature in 0.1 C, pressure in 0.1 hPa. The
# values are those of its emulated sensor, see app/sense7_basic/src/sensors_emul.h.
PRESSURE_FILE_ID = 53
PRESSURE_FILE = struct.pack('<iii', 3, 215, 10132)

# Input event type and the key code of the first button of each node
EV_KEY = 1
INPUT_KEY_0 = 11
INPUT_KEY_1 = 2


class Shell:
    """The shell of a node on its first UART, which also shows its log messages."""

    def __init__(self, node: Node) -> None:
        self.name = node.name
        self.fd = os.open(node.wait_for_pty('uart', timeout=10), os.O_RDWR | os.O_NOCTTY)
        # Keep what the node has sent since: setraw() discards it by default
        tty.setraw(self.fd, termios.TCSANOW)
        self.output = ''
        self.cond = threading.Condition()
        self.stop = threading.Event()
        self.thread = threading.Thread(target=self._read, daemon=True)
        self.thread.start()

    def _read(self) -> None:
        while not self.stop.is_set():
            ready, _, _ = select.select([self.fd], [], [], 0.1)
            if not ready:
                continue
            try:
                data = os.read(self.fd, 1024)
            except OSError:
                break
            with self.cond:
                self.output += ANSI_ESCAPE.sub('', data.decode(errors='replace'))
                self.cond.notify_all()

    def press_button(self, code: int) -> None:
        for value in (1, 0):
            os.write(self.fd, f'input report {EV_KEY} {code} {value} 1\r\n'.encode())

    def wait_for(self, pattern: str, timeout: float) -> bool:
        regex = re.compile(pattern)
        with self.cond:
            return self.cond.wait_for(lambda: regex.search(self.output), timeout=timeout)

    def close(self) -> None:
        self.stop.set()
        self.thread.join(timeout=5)
        os.close(self.fd)
        logger.debug('%s shell output:\n%s', self.name, self.output)


def holds_file(frame: Frame, uid: int, file_id: int, data: bytes) -> bool:
    """Whether a gateway frame holds a file of a node, with the given content."""
    if frame.type != FRAME_TYPE_ALP_DATA:
        return False
    try:
        actions = parse_alp(frame.payload)
    except ValueError:
        return False
    files = [a for a in actions if a.op == ALP_OP_RETURN_FILE_DATA and a.file_id == file_id]
    status = [a for a in actions if a.op == ALP_OP_STATUS and a.itf_id == ALP_ITF_ID_D7ASP]
    return (
        len(files) == 1
        and files[0].offset == 0
        and files[0].data == data
        and len(status) == 1
        and uid.to_bytes(8, 'big') in status[0].data
    )


def node_args(names: list[str], tmp_path: Path) -> list[list[str]]:
    """The arguments of nodes sharing a radio channel, with device IDs 1, 2 and so on."""
    port = find_free_udp_ports(len(names))
    return [
        [
            f'--sx127x-air-nodes={len(names)}',
            f'--sx127x-air-port={port}',
            f'--sx127x-air-id={index}',
            f'--device_id={index + 1}',
            # Each node draws its own random numbers, such as its CSMA-CA slots
            f'--seed={index + 1}',
            f'--eeprom={tmp_path / name}.bin',
        ]
        for index, name in enumerate(names)
    ]


def test_buttons_reach_gateway(build_dirs, start_node, tmp_path: Path):
    args = node_args([GATEWAY, LINK7, PUSH7], tmp_path)
    gateway = start_node('gateway', build_dirs[GATEWAY], args[0], open_uart=True)
    link7 = start_node('link7', build_dirs[LINK7], args[1])
    push7 = start_node('push7', build_dirs[PUSH7], args[2])

    assert gateway.wait_for_line(r'DASH7 gateway ready', timeout=10), 'Gateway did not start'
    assert link7.wait_for_line(r'LINK7 booted', timeout=10), 'LINK7 did not start'
    assert push7.wait_for_line(r'PUSH7 booted', timeout=10), 'PUSH7 did not start'

    for node, uid, code in ((link7, 2, INPUT_KEY_0), (push7, 3, INPUT_KEY_1)):
        shell = Shell(node)
        try:
            shell.press_button(code)

            # Button 0 pressed, then released
            for data in (bytes([0, 1, 1]), bytes([0, 0, 0])):
                frame = gateway.wait_for_frame(
                    lambda f, uid=uid, data=data: holds_file(f, uid, BUTTON_FILE_ID, data),
                    timeout=30,
                )
                assert frame is not None, f'{node.name}: button file {data.hex()} not received'

            # The gateway acknowledged both transmissions
            for tag in (1, 2):
                assert shell.wait_for(rf'Command {tag} completed', timeout=30), (
                    f'{node.name}: transmission {tag} not acknowledged'
                )
        finally:
            shell.close()


def test_pressure_reaches_gateway(build_dirs, start_node, tmp_path: Path):
    args = node_args([GATEWAY, SENSE7], tmp_path)
    gateway = start_node('gateway', build_dirs[GATEWAY], args[0], open_uart=True)
    sense7 = start_node('sense7', build_dirs[SENSE7], args[1])

    assert gateway.wait_for_line(r'DASH7 gateway ready', timeout=10), 'Gateway did not start'
    assert sense7.wait_for_line(r'SENSE7 booted', timeout=10), 'SENSE7 did not start'

    # Measured every 20 seconds
    frame = gateway.wait_for_frame(
        lambda f: holds_file(f, 2, PRESSURE_FILE_ID, PRESSURE_FILE), timeout=50
    )
    assert frame is not None, 'Pressure file not received'
