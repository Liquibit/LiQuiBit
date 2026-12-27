# Copyright (c) 2026 LiQuiBit
# SPDX-License-Identifier: Apache-2.0

"""A LINK7 and a PUSH7 node report their button presses to a DASH7 gateway.

The three nodes are native_sim processes sharing the emulated radio channel.
The buttons of the nodes are pressed with the input shell on their first
UART, and the gateway forwards the received files to its host on its second
UART.
"""

import logging
import os
import re
import select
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

# Button file of the LiQuiBit nodes: button ID, pressed, state of all buttons
BUTTON_FILE_ID = 51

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


def button_file(frame: Frame, uid: int, data: bytes) -> bool:
    """Whether a gateway frame holds the button file of a node, with the given content."""
    if frame.type != FRAME_TYPE_ALP_DATA:
        return False
    try:
        actions = parse_alp(frame.payload)
    except ValueError:
        return False
    files = [a for a in actions if a.op == ALP_OP_RETURN_FILE_DATA and a.file_id == BUTTON_FILE_ID]
    status = [a for a in actions if a.op == ALP_OP_STATUS and a.itf_id == ALP_ITF_ID_D7ASP]
    return (
        len(files) == 1
        and files[0].offset == 0
        and files[0].data == data
        and len(status) == 1
        and uid.to_bytes(8, 'big') in status[0].data
    )


def test_buttons_reach_gateway(build_dirs, start_node, tmp_path: Path):
    port = find_free_udp_ports(3)
    nodes = [(GATEWAY, 1), (LINK7, 2), (PUSH7, 3)]

    def args(index: int) -> list[str]:
        name, device_id = nodes[index]
        return [
            '--sx127x-air-nodes=3',
            f'--sx127x-air-port={port}',
            f'--sx127x-air-id={index}',
            f'--device_id={device_id}',
            # Each node draws its own random numbers, such as its CSMA-CA slots
            f'--seed={device_id}',
            f'--eeprom={tmp_path / name}.bin',
        ]

    gateway = start_node('gateway', build_dirs[GATEWAY], args(0), open_uart=True)
    link7 = start_node('link7', build_dirs[LINK7], args(1))
    push7 = start_node('push7', build_dirs[PUSH7], args(2))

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
                    lambda f, uid=uid, data=data: button_file(f, uid, data), timeout=30
                )
                assert frame is not None, f'{node.name}: button file {data.hex()} not received'

            # The gateway acknowledged both transmissions
            for tag in (1, 2):
                assert shell.wait_for(rf'Command {tag} completed', timeout=30), (
                    f'{node.name}: transmission {tag} not acknowledged'
                )
        finally:
            shell.close()
