.. zephyr:board:: push7

Overview
********

The LiQuiBit PUSH7 is a battery powered DASH7 sensor node built around the
Murata Type ABZ (CMWX1ZZABZ) module, which contains an STMicroelectronics
STM32L072CZ microcontroller and a Semtech SX1276 sub-GHz transceiver. The board
has three push buttons, a LED, a temperature and humidity sensor, an ambient
light sensor, a passive infrared motion detector and a hall effect switch.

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
- One white LED, three push buttons
- Texas Instruments HDC1080 temperature and humidity sensor (I2C address 0x40)
- Vishay VEML7700 ambient light sensor (I2C address 0x10)
- Excelitas PYD 1598 passive infrared motion detector, with switched supply
- Hall effect switch, with switched supply
- Battery voltage measurement through a 10 kΩ / 6.04 kΩ divider
- USART1 serial port

Supported Features
==================

.. zephyr:board-supported-hw::

Revisions
=========

Revision 3 is the default. Build for revision 2 with the ``push7@2`` board
target. Both revisions have the same peripherals, on different pins. They
correspond to the ``PUSH7_V3`` and ``PUSH7`` platforms of the bare-metal
Sub-IoT build.

Connections and IOs
===================

.. list-table::
   :header-rows: 1

   * - Function
     - Revision 3
     - Revision 2
     - Devicetree
   * - White LED
     - PA0
     - PA4
     - ``led0``
   * - Button 1 (active high, pull-down)
     - PA3
     - PB5
     - ``sw0``, ``INPUT_KEY_1``
   * - Button 2 (active high, pull-down)
     - PB7
     - PB2
     - ``sw1``, ``INPUT_KEY_2``
   * - Button 3 (active high, pull-down)
     - PB15
     - PB6
     - ``sw2``, ``INPUT_KEY_3``
   * - Motion detector DOCI
     - PB14
     - PA3
     - ``excelitas,pyd1598`` ``doci-gpios``
   * - Motion detector SERIN
     - PB12
     - PA2
     - ``excelitas,pyd1598`` ``serin-gpios``
   * - Motion detector supply
     - PB13
     - PB14
     - ``excelitas,pyd1598`` ``supply-gpios``
   * - Hall effect switch output
     - PA2
     - PB15
     - ``liquibit,hall-switch`` ``out-gpios``
   * - Hall effect switch supply
     - PB2
     - PA8
     - ``liquibit,hall-switch`` ``supply-gpios``
   * - Battery voltage
     - PA4 (ADC channel 4)
     - PA5 (ADC channel 5)
     - ``vbatt`` voltage divider
   * - I2C1 SCL / SDA (400 kHz)
     - PB8 / PB9
     - PB8 / PB9
     - ``&i2c1``
   * - USART1 TX / RX (console)
     - PA9 / PA10
     - PA9 / PA10
     - ``zephyr,console``
   * - SX1276 TCXO supply
     - PH1
     - PH1
     - ``&lora`` ``tcxo-power-gpios``

The SX1276 is connected inside the module: SPI1 (PB3, PA6, PA7, chip select
PA15), reset PC0, DIO0 to DIO3 on PB4, PB1, PB0 and PC13, and the RF switch on
PA1 (RX), PC2 (RFO) and PC1 (PA_BOOST). DIO4 and DIO5 (PA5 and PA4) are not
used, as these pins have other functions on the board.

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

Build and flash an application, here the PUSH7 button application of the
LiQuiBit module:

.. zephyr-app-commands::
   :app: app/push7_button
   :board: push7
   :goals: build flash

The console is on USART1, at 115200 baud.

Debugging
=========

.. zephyr-app-commands::
   :app: app/push7_button
   :board: push7
   :goals: debug
