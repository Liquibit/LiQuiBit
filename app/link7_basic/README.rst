.. zephyr:code-sample:: liquibit-link7-basic
   :name: LINK7 basic
   :relevant-api: input_interface sensor_interface

   Transmit button events and the battery voltage over DASH7.

Overview
********

This application turns a LiQuiBit LINK7 into a DASH7 node, using the Sub-IoT
stack. It pushes D7AP files to the gateways in range as unsolicited ALP return
file data actions, on access class 0x01, encrypted with AES-CTR:

.. list-table::
   :header-rows: 1

   * - File
     - ID
     - Content
   * - Button
     - 51
     - Button index, pressed (1) or released (0), bitmask of pressed buttons
   * - Device state
     - 56
     - Battery voltage in mV (16 bits), hardware and software versions
   * - Button configuration
     - 61
     - Transmit on release, transmit on press, menu, enabled
   * - Device state configuration
     - 66
     - Interval in seconds (32 bits, default 300), queue LED, enabled,
       transmission power in dBm (default 15)
   * - State machine
     - 79
     - Current and previous application state

All multi-byte values are little-endian. The configuration files are stored in
the EEPROM and can be written over the air; the changes are applied right away
and the new configuration is transmitted.

The files are queued and transmitted one at a time. A file without
acknowledgement is retried up to 5 times. The LED flashes when the queue gets
empty.

Building and Running
********************

The application is part of the LiQuiBit module. Build it for the LINK7 board:

.. zephyr-app-commands::
   :app: app/link7_basic
   :board: link7
   :goals: build flash
   :compact:

It also runs on :zephyr:board:`native_sim` (``native_sim/native/64`` on 64-bit
hosts), with an emulated SX1276 transceiver, an emulated button and an emulated
ADC:

.. zephyr-app-commands::
   :app: app/link7_basic
   :board: native_sim/native/64
   :goals: run
   :compact:

Sample Output
=============

.. code-block:: console

   <inf> link7_basic: Entering state 1
   <inf> link7_basic: LINK7 booted
