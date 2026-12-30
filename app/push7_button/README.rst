.. zephyr:code-sample:: liquibit-push7-button
   :name: PUSH7 button
   :relevant-api: input_interface sensor_interface gpio_interface

   DASH7 sensor node with buttons, environmental sensors and a motion detector.

Overview
********

This application turns a LiQuiBit PUSH7 into a DASH7 sensor node, using the
Sub-IoT stack. It pushes D7AP files to the gateways in range as unsolicited
ALP return file data actions, on access class 0x01, encrypted with AES-CTR.

Every sensor has a volatile data file, transmitted when it changes, and a
permanent configuration file, stored in the EEPROM, which can be written over
the air:

.. list-table::
   :header-rows: 1

   * - Sensor
     - Data file
     - Configuration file
   * - Buttons
     - 51: button index, pressed, bitmask of pressed buttons
     - 61: transmit on release, transmit on press, menu, enabled
   * - Humidity and temperature (HDC1080)
     - 53: humidity and temperature in tenths (two signed 32-bit values)
     - 63: interval in seconds (32 bits, default 300), enabled
   * - Device state
     - 56: battery voltage in mV (16 bits), hardware and software versions
     - 66: interval in seconds (default 300), queue LED, enabled, power in dBm
   * - Light (VEML7700)
     - 57: light level (32 bits) in 0.1 lux for the periodic measurements
       and in 0.001 lux for the threshold crossings, raw counts (16 bits),
       high and low threshold flags
     - 67: interval, integration time, persistence, gain, high and low
       thresholds in counts, light detection, power saving mode, check
       interval in seconds, threshold margin, enabled
   * - Motion (PYD 1598)
     - 58: motion (1) or end of blind time (0)
     - 68: transmit masks, signal source, window time, pulse count, blind
       time in seconds (16 bits), threshold, enabled (default disabled)
   * - Hall effect switch
     - 59: switch output level
     - 69: transmit on 0, transmit on 1, enabled

File 79 holds the current and previous application state. All multi-byte
values are little-endian.

Application states
==================

The buttons held at a power-on or pin reset select the application state. The
LED flashes as many times as the number of the state. After any other reset, the
device starts in the operational state.

A configuration state ends 10 minutes after the last use of a button, or at the
next reset. The sleep state only ends at a reset.

.. list-table::
   :header-rows: 1

   * - Buttons at boot
     - State
     - Behavior
   * - None
     - Operational (1)
     - Sensors measure and transmit. The configuration files are transmitted
       after a configuration state.
   * - 1
     - Sensor configuration (2)
     - A button combination selects a setting: 1 humidity, 2 light, 3 motion,
       1+2 hall effect, 1+3 buttons, 2+3 queue LED, 1+2+3 high transmission
       power. The first press shows the setting (1 flash: enabled, 2 flashes:
       disabled), the next presses toggle it.
   * - 2
     - Interval configuration (3)
     - The interval of the humidity and light sensors starts from 0, each
       release of button 1, 2 or 3 adds 30 s, 10 min or 2 h.
   * - 3
     - Sleep (5)
     - Nothing is measured nor transmitted.
   * - 2 and 3
     - Test (4)
     - Sensors measure and transmit as in the operational state, with their
       configured intervals. Buttons 1, 2 and 3 also measure the humidity,
       the light and the battery right away.
   * - 1 and 3
     - Light detection configuration (6)
     - Button 1 shows, then toggles the light detection. Buttons 2 and 3 set
       the high and low thresholds from the current light level.

In light detection mode, the light is checked every few seconds and the light
file is transmitted when it crosses a threshold.

Building and Running
********************

The application is part of the LiQuiBit module. Build it for the PUSH7 board
(revision 3, or ``push7@2`` for revision 2):

.. zephyr-app-commands::
   :app: app/push7_button
   :board: push7
   :goals: build flash
   :compact:

It also runs on :zephyr:board:`native_sim` (``native_sim/native/64`` on 64-bit
hosts), with an emulated SX1276 transceiver, emulated buttons, motion detector,
hall effect switch and ADC. There is no humidity nor light sensor.

.. zephyr-app-commands::
   :app: app/push7_button
   :board: native_sim/native/64
   :goals: run
   :compact:

Sample Output
=============

.. code-block:: console

   <inf> push7_button: Entering state 1
   <inf> push7_button: PUSH7 booted, buttons 0
