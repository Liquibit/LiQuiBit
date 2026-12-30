.. zephyr:code-sample:: liquibit-sense7-basic
   :name: SENSE7 basic
   :relevant-api: i2c_interface sensor_interface

   Transmit pressure, temperature and battery voltage over DASH7.

Overview
********

This application turns a LiQuiBit SENSE7 into a DASH7 node, using the Sub-IoT
stack. It pushes D7AP files to the gateways in range as unsolicited ALP return
file data actions, on access class 0x01, encrypted with AES-CTR.

It is not tested on hardware, only on :zephyr:board:`native_sim`.

.. list-table::
   :header-rows: 1

   * - File
     - ID
     - Content
   * - Pressure
     - 53
     - Number of polls of the sensor, temperature in 0.1 degree Celsius,
       pressure in 0.1 hPa (three signed 32-bit values)
   * - Device state
     - 56
     - Battery voltage in mV (16 bits), hardware and software versions
   * - Pressure configuration
     - 63
     - Interval in seconds (32 bits, default 20), enabled
   * - Device state configuration
     - 66
     - Interval in seconds (32 bits, default 300), queue LED, enabled,
       transmission power in dBm (default 10)
   * - State machine
     - 79
     - Current and previous application state

All multi-byte values are little-endian. The configuration files are stored in
the EEPROM and can be written over the air; the changes are applied right away
and the new configuration is transmitted.

The files are the same as those of the original firmware. Other nodes have
their humidity in the first value of file 53, but the SENSE7 has no humidity
sensor: this value is the number of times that the pressure sensor was asked
for its data before it was ready. The application stops asking at 51: the other
two values may then be old ones. If the sensor does not answer, nothing is
transmitted and the next measurement tries again.

The accelerometer and the infrared sensor are put to sleep at boot and not used,
as in the original firmware. Its files for them (73 to 76), which it never
transmitted, do not exist here.

Building and Running
********************

The application is part of the LiQuiBit module. Build it for the SENSE7 board:

.. zephyr-app-commands::
   :app: app/sense7_basic
   :board: sense7
   :goals: build flash
   :compact:

It also runs on :zephyr:board:`native_sim` (``native_sim/native/64`` on 64-bit
hosts), with an emulated SX1276 transceiver, emulated sensors and an emulated
ADC:

.. zephyr-app-commands::
   :app: app/sense7_basic
   :board: native_sim/native/64
   :goals: run
   :compact:

Sample Output
=============

.. code-block:: console

   <inf> sense7_basic: Entering state 1
   <inf> sense7_basic: SENSE7 booted
