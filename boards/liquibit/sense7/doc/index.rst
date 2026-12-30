.. zephyr:board:: sense7

Overview
********

The LiQuiBit SENSE7 is a DASH7 sensor node built around the Murata Type ABZ
(CMWX1ZZABZ) module, which contains an STMicroelectronics STM32L072CZ
microcontroller and a Semtech SX1276 sub-GHz transceiver. The board has a LED,
a pressure and temperature sensor, an accelerometer and an infrared presence
sensor.

.. warning::

   This board support is not tested on hardware. It is written from the source
   code of the original firmware (Sub-IoT platform ``SENSE7_V1``), without a
   schematic, and was only built.

Hardware
********

- STM32L072CZ: Arm Cortex-M0+ at 32 MHz, 192 KiB flash, 20 KiB RAM,
  6 KiB data EEPROM
- Semtech SX1276 transceiver on SPI1. The TCXO of the module is powered from
  PH1.
- 32.768 kHz crystal (LSE), clocking LPTIM1, the system timer, so that the
  microcontroller enters STOP mode when idle (``CONFIG_PM``). The board
  does not start without it: the clock driver waits for the crystal at boot,
  before the watchdog is started. A reset would only start the same wait again.
- One LED
- Bosch BMP580, BMP581 or BMP585 pressure and temperature sensor (I2C address
  0x46)
- Bosch BMA400 accelerometer (I2C address 0x14)
- STMicroelectronics STHS34PF80 infrared presence and motion sensor (I2C
  address 0x5A)
- Battery voltage measurement through a 10 kΩ / 6.04 kΩ divider

Supported Features
==================

.. zephyr:board-supported-hw::

The accelerometer and the infrared sensor are not in the devicetree: Zephyr has
no driver for the STHS34PF80, and only one on SPI for the BMA400. The driver of
the pressure sensor does not fit in the RAM of the microcontroller together with
the DASH7 stack: applications set ``CONFIG_BMP581=n`` and read the sensor over
I2C.

Connections and IOs
===================

.. list-table::
   :header-rows: 1

   * - Function
     - Pin
     - Devicetree
   * - LED
     - PB7
     - ``led0``
   * - Battery voltage
     - PA4 (ADC channel 4)
     - ``vbatt`` voltage divider
   * - I2C1 SCL / SDA (400 kHz)
     - PB8 / PB9
     - ``&i2c1``
   * - Pressure sensor interrupt
     - PB6
     - not used
   * - Accelerometer interrupt
     - PA12
     - not used
   * - Infrared sensor interrupt
     - PB2
     - not used
   * - USART1 TX / RX (console)
     - PA9 / PA10
     - ``zephyr,console``
   * - SX1276 TCXO supply
     - PH1
     - ``&lora`` ``tcxo-power-gpios``

The SX1276 is connected inside the module: SPI1 (PB3, PA6, PA7, chip select
PA15), reset PC0, DIO0 to DIO3 on PB4, PB1, PB0 and PC13, and the RF switch on
PA1 (RX), PC2 (RFO) and PC1 (PA_BOOST). DIO4 and DIO5 (PA5 and PA4) are not
used, PA4 measures the battery voltage.

The ADC reference is 3.3 V, from the factor that the original firmware uses for
the battery voltage. The LINK7 and the PUSH7 have 2.7 V: compare the first
measurement with a meter.

The board devicetree selects the data EEPROM for the Sub-IoT file system
(``zephyr,sub-iot-eeprom``). The SX1276 is the ``lora0`` radio, which the Sub-IoT
DASH7 stack drives in GFSK mode through the Zephyr LoRa driver.

Programming and Debugging
*************************

.. zephyr:board-supported-runners::

The board is programmed over SWD (PA13 and PA14), with an ST-LINK or a J-Link
probe.

Do not run an image of the PUSH7 on this board: PUSH7 revision 3 drives PB2,
which is an output of the infrared sensor here.

Flashing
========

Build and flash an application, here the SENSE7 basic application of the
LiQuiBit module:

.. zephyr-app-commands::
   :app: app/sense7_basic
   :board: sense7
   :goals: build flash

The console is on USART1, at 115200 baud. Whether its pins are on a connector is
not known.

Debugging
=========

.. zephyr-app-commands::
   :app: app/sense7_basic
   :board: sense7
   :goals: debug
