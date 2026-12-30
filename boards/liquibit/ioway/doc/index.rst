.. zephyr:board:: ioway

Overview
********

The LiQuiBit IOWAY is a DASH7 gateway. Its DASH7 part, which this board
describes, is built around the Murata Type ABZ (CMWX1ZZABZ) module, which
contains an STMicroelectronics STM32L072CZ microcontroller and a Semtech SX1276
sub-GHz transceiver. An ESP32-C3 on the same board connects it to the network,
and a CP2102N USB bridge gives access to the serial ports of both.

This is the board marked "IOWAY V2". The later IOWAY, a LINK7 on an Olimex
ESP32-PoE, uses the :zephyr:board:`link7` board.

.. note::

   This board definition is not tested on hardware. It follows the
   ``IOWAY_gateway`` platform of the bare-metal Sub-IoT build. No schematic was
   available, and the active level of the push button is derived from its
   pull-up.

Hardware
********

- STM32L072CZ: Arm Cortex-M0+ at 32 MHz, 192 KiB flash, 20 KiB RAM,
  6 KiB data EEPROM
- Semtech SX1276 transceiver on SPI1. The TCXO of the module is powered from
  PH1.
- 32.768 kHz crystal (LSE), clocking LPTIM1, the system timer of applications
  with ``CONFIG_PM``. The board does not start without it: the clock driver
  waits for the crystal at boot, before the watchdog is started. A reset would
  only start the same wait again.
- One LED, one push button
- USART1 serial port, to the ESP32 or the USB bridge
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
     - PB2
     - ``led0``
   * - Push button (active low, pull-up)
     - PB6
     - ``sw0``, ``INPUT_KEY_0``
   * - USART1 TX / RX (host)
     - PA9 / PA10
     - ``zephyr,sub-iot-uart``
   * - USART2 TX / RX (console)
     - PA2 / PA3
     - ``zephyr,console``
   * - SX1276 TCXO supply
     - PH1
     - ``&lora`` ``tcxo-power-gpios``

The SX1276 is connected inside the module: SPI1 (PB3, PA6, PA7, chip select
PA15), reset PC0, DIO0 to DIO5 on PB4, PB1, PB0, PC13, PA5 and PA4, and the RF
switch on PA1 (RX), PC2 (RFO) and PC1 (PA_BOOST).

The board devicetree selects the data EEPROM for the Sub-IoT file system
(``zephyr,sub-iot-eeprom``). The SX1276 is the ``lora0`` radio, which the Sub-IoT
DASH7 stack drives in GFSK mode through the Zephyr LoRa driver.

Serial ports
============

Jumpers connect two of the three chips to each other. With the USB-A connector
at the top:

.. list-table::
   :header-rows: 1

   * - Signal
     - Jumper pin
   * - USART1 TX (PA9)
     - J3 pin 2, bottom
   * - USART1 RX (PA10)
     - J3 pin 4, bottom, and J4 left, bottom
   * - ESP32 UART0 RX (GPIO20)
     - J3 pin 1, bottom
   * - ESP32 UART0 TX (GPIO21)
     - J3 pin 3, bottom, and J4 right, bottom
   * - USB bridge RX
     - J3 pins 1 and 2, top
   * - USB bridge TX
     - J3 pins 3 and 4, top

Where PA2 and PA3, the console, are accessible on the board is not documented.

Programming and Debugging
*************************

.. zephyr:board-supported-runners::

The board is programmed through SWD (PA13 and PA14) with an ST-LINK or a J-Link
probe, or through the USB bridge with the boot loader of the microcontroller.
No connector for the probe is documented: the footprint marked "PROG MODEM" is
not fitted, and its pinout is unknown.

Flashing
========

Build and flash an application, here the gateway application of the LiQuiBit
module:

.. zephyr-app-commands::
   :app: app/gateway
   :board: ioway
   :goals: build flash

To program the board over USB instead:

#. Connect USART1 to the USB bridge with the jumpers on J3.
#. Hold the RESET MODEM and BOOT MODEM buttons, release RESET MODEM first, then
   BOOT MODEM.
#. Write :file:`build/zephyr/zephyr.hex` with STM32CubeProgrammer, with the
   serial port of the USB bridge and "UART" as the interface.
#. Put the jumpers back to connect USART1 to the ESP32.

The console is on USART2, at 115200 baud.

Debugging
=========

.. zephyr-app-commands::
   :app: app/gateway
   :board: ioway
   :goals: debug
