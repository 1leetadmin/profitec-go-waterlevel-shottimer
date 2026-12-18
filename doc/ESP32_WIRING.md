# ESP32 wiring (screw-terminal adapter)

Parts: ESP32 DevKit (ESP32-WROOM-32) on the screw-terminal adapter, 1.8" 128x160
TFT (ST7735), KY-040 rotary encoder, GY-521 (MPU6050) vibration sensor.

**Untested on hardware.** The pins below match the firmware in `esp32/`.

## Rules

* **3.3 V only.** Power the screen, the encoder and the GY-521 from **3V3**, never
  from VIN/5V. ESP32 pins are not 5 V tolerant.
* Use the GPIO numbers. The adapter and the board print them as `D23`, `G23`,
  `P23`, `IO23` or just `23`. GPIO16 and GPIO17 are often printed `RX2` and `TX2`.
* Works the same on the 30-pin and the 38-pin ESP32 boards. Every pin used here
  exists on both.
* Avoided on purpose: GPIO0, 2, 5, 12, 15 (boot "strapping" pins), GPIO6-11 (flash
  chip), GPIO1/3 (USB serial), GPIO34-39 (inputs only, no pull-ups).

## Screen: 1.8" TFT (SPI)

The label on your screen may use any of the names in the middle column.

| TFT pin | Also called | ESP32 |
|---|---|---|
| VCC | VDD | **3V3** |
| GND | | GND |
| SCL | SCK, CLK | **GPIO18** |
| SDA | MOSI, DIN | **GPIO23** |
| RES | RST, RESET | **GPIO4** |
| DC | A0, RS | **GPIO16** (RX2) |
| CS | | **GPIO17** (TX2) |
| BLK | LED, BL | **GPIO32** (brightness) |

* If the screen has a **J1** solder pad, it is meant to be bridged when the screen
  runs on 3.3 V. Most screens work without it; bridge it if the picture is dim or
  flickers.
* If the screen stays dark but the board runs, wire BLK/LED straight to 3V3 to
  test. You lose the dimming but nothing else.
* If the picture is shifted, has a stripe of noise along one edge, or the colours
  are wrong, change **Panel type** and **Swap red/blue** in the menu (or on the web
  page). There are five panel types because these screens differ between batches.

## Vibration sensor: GY-521 / MPU6050 (I2C)

| GY-521 pin | ESP32 |
|---|---|
| VCC | **3V3** |
| GND | GND |
| SCL | **GPIO22** |
| SDA | **GPIO21** |
| XDA, XCL, AD0, INT | leave unconnected |

* Mount it **rigidly** on the machine body or frame close to the pump: a screw or a
  blob of hot glue, not double-sided foam (foam soaks up the vibration).
* Keep it off the boiler and away from hot metal. The chip is rated to 85 °C.
* Keep the I2C cable short, ideally under 50 cm, and twist SDA with GND and SCL
  with GND. A long or loose cable is the usual cause of "No vibration sensor".
* After mounting, run **Auto-calibrate** once (see `doc/ESP32.md`).

## Rotary encoder: KY-040

| KY-040 pin | ESP32 |
|---|---|
| + | **3V3** (not 5 V) |
| GND | GND |
| CLK | **GPIO25** |
| DT | **GPIO26** |
| SW | **GPIO27** |

If turning right moves the wrong way, swap the CLK and DT wires.

## Power

Power the ESP32 through its USB socket from a phone charger. Don't take power from
inside the machine unless it is a proper, isolated 5 V supply. Keep all wires clear
of hot parts and mains wiring, and unplug the machine before opening it.

## All connections in one list

| ESP32 | Goes to |
|---|---|
| 3V3 | TFT VCC, GY-521 VCC, KY-040 + |
| GND | TFT GND, GY-521 GND, KY-040 GND |
| GPIO4 | TFT RES |
| GPIO16 (RX2) | TFT DC |
| GPIO17 (TX2) | TFT CS |
| GPIO18 | TFT SCL |
| GPIO21 | GY-521 SDA |
| GPIO22 | GY-521 SCL |
| GPIO23 | TFT SDA |
| GPIO25 | KY-040 CLK |
| GPIO26 | KY-040 DT |
| GPIO27 | KY-040 SW |
| GPIO32 | TFT BLK / LED |
