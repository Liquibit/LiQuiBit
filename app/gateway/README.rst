.. zephyr:code-sample:: liquibit-gateway
   :name: LiQuiBit gateway

   Forward received DASH7 messages to a host over a serial port.

Overview
********

This application is the DASH7 part of the LiQuiBit IOWAY gateway. It builds the
gateway sample of the Sub-IoT module for the LiQuiBit boards: it listens
continuously on access class 0x01, acknowledges the received messages and
forwards their ALP commands to the host, the ESP32 of the gateway. The host can
also send ALP commands. The LED blinks for every received command.

There are two IOWAY gateways:

.. list-table::
   :header-rows: 1

   * - Hardware
     - Board
     - Host interface
     - Highest transmit power
   * - Board marked "IOWAY V2"
     - :zephyr:board:`ioway`
     - USART1 (PA9 / PA10)
     - 15 dBm
   * - LINK7 on an Olimex ESP32-PoE
     - :zephyr:board:`link7`
     - USART2 (PA2 / PA3)
     - 20 dBm

The host interface runs at 115200 baud, 8N1, without flow control. These
settings are those of the original firmware. The push button, which turned the
blinking of the LED off and on there, is not used.

The boards have no console and no log messages: the host uses the serial port.

.. note::

   This application is not tested on IOWAY hardware, only built for it. It runs
   on the simulated board.

Building and Running
********************

The application is part of the LiQuiBit module. Build it for the board of the
gateway:

.. zephyr-app-commands::
   :app: app/gateway
   :board: ioway
   :goals: build flash
   :compact:

The first start after the original firmware replaces the files in the EEPROM by
the default ones: settings that were changed are lost.

It also runs on :zephyr:board:`native_sim` (``native_sim/native/64`` on 64-bit
hosts), with an emulated SX1276 transceiver and the host interface on the second
UART:

.. zephyr-app-commands::
   :app: app/gateway
   :board: native_sim/native/64
   :goals: run
   :compact:

Sample Output
=============

On ``native_sim``:

.. code-block:: console

   <inf> gateway: DASH7 gateway ready
