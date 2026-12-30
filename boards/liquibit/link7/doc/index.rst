.. zephyr:board:: link7

Overview
********

The LiQuiBit LINK7 is a DASH7 node built around the Murata Type ABZ
(CMWX1ZZABZ) module, which contains an STMicroelectronics STM32L072CZ
microcontroller and a Semtech SX1276 sub-GHz transceiver. The board adds a
push button, a LED, a battery voltage divider and a serial port.

Hardware
********

- STM32L072CZ: Arm Cortex-M0+ at 32 MHz, 192 KiB flash, 20 KiB RAM,
  6 KiB data EEPROM
- Semtech SX1276 transceiver on SPI1, used with its PA_BOOST output. The TCXO
  of the module is powered from PH1.
- 32.768 kHz crystal (LSE), clocking LPTIM1, the system timer, so that the
  microcontroller enters STOP mode when idle (``CONFIG_PM``). The board
  does not start without it: the clock driver waits for the crystal at boot,
  before the watchdog is started. A reset would only start the same wait again.
- One LED, one push button
- Battery voltage measurement through a 10 kΩ / 6.04 kΩ divider
- USART2 serial port

Supported Features
==================

.. zephyr:board-supported-hw::

Connections and IOs
===================

.. list-table::
   :header-rows: 1

   * - Function
     - Pin
     - Devicetree
   * - LED
     - PB8
     - ``led0``
   * - Push button (active high, pull-down)
     - PB15
     - ``sw0``, ``INPUT_KEY_0``
   * - Battery voltage
     - PA5 (ADC channel 5)
     - ``vbatt`` voltage divider
   * - USART2 TX / RX (console)
     - PA2 / PA3
     - ``zephyr,console``
   * - SX1276 TCXO supply
     - PH1
     - ``&lora`` ``tcxo-power-gpios``

The SX1276 is connected inside the module: SPI1 (PB3, PA6, PA7, chip select
PA15), reset PC0, DIO0 to DIO3 on PB4, PB1, PB0 and PC13, and the RF switch on
PA1 (RX), PC2 (RFO) and PC1 (PA_BOOST). DIO4 and DIO5 (PA5 and PA4) are not
used, PA5 measures the battery voltage.

The ADC reference is the 2.7 V supply of the board.

The board devicetree selects the data EEPROM for the Sub-IoT file system
(``zephyr,sub-iot-eeprom``). The SX1276 is the ``lora0`` radio, which the Sub-IoT
DASH7 stack drives in GFSK mode through the Zephyr LoRa driver.

Programming and Debugging
*************************

.. zephyr:board-supported-runners::

The board is programmed through its SWD connector, with an ST-LINK or a
J-Link probe.

Flashing
========

Build and flash an application, here the LINK7 basic application of the
LiQuiBit module:

.. zephyr-app-commands::
   :app: app/link7_basic
   :board: link7
   :goals: build flash

The console is on USART2, at 115200 baud.

Debugging
=========

.. zephyr-app-commands::
   :app: app/link7_basic
   :board: link7
   :goals: debug
