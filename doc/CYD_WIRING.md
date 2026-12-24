# CYD wiring

Board: Guition **ESP32-2432S028** ("Cheap Yellow Display"). The screen, touch,
RGB LED, light sensor and speaker amplifier are already on the board. The only
thing you connect is the **GY-521** vibration sensor, on the 4-pin plug
**CN1**, plus (optionally) a speaker. **Untested on hardware.**

## The CN1 plug

CN1 is a small 4-pin JST 1.25 mm socket on the edge of the board. Most CYDs
come with a matching cable. The pin names are printed next to it:

| CN1 pin | Name on the board | GY-521 |
|---|---|---|
| 1 | GND | GND |
| 2 | IO22 | SCL |
| 3 | IO27 | SDA |
| 4 | 3.3V | VCC |

Go by the printed names, not by cable colours: the colours on these cables
differ from batch to batch.

## GY-521 (MPU6050)

| GY-521 | CYD CN1 |
|---|---|
| VCC | **3.3V** |
| GND | **GND** |
| SCL | **IO22** |
| SDA | **IO27** |
| XDA, XCL, AD0, INT | not connected |

* 3.3 V only. Never 5 V.
* Mount the GY-521 firmly on the machine body (screw or strong double-sided
  tape on the metal, near the pump if you can). It must shake with the pump.
* Keep the cable between the GY-521 and the CYD reasonably short (up to about
  1 m) and away from mains wiring; it's an I2C bus, which doesn't like long
  runs.
* The Home screen shows "No vibration sensor (check GY-521 on CN1)" if it
  doesn't answer. Check SDA/SCL aren't swapped first.

## Speaker (optional)

Any small 8 ohm speaker (0.5 to 1 W; the printed case fits a 20 mm round one)
on the 2-pin socket marked **SPEAK** (JST 1.25 mm). Polarity doesn't matter.
Setup > Beeps, Test beep.

## microSD card (optional)

Any FAT32 microSD card (up to 32 GB) in the slot on the back. The timer then
writes `e61/shots.csv` and a graph per run in `e61/runs/`. Settings > microSD
log turns it off.

## Power

The CYD needs 5 V through either USB socket (micro-USB or USB-C), 1 A is
plenty. Use a separate USB phone charger in a wall socket, not a supply inside
the machine, and a USB cable routed away from the steam wand, boiler and drip
tray. See `doc/CYD_INSTALL.md`.

## Pins used on the board (for reference)

| Function | GPIO |
|---|---|
| Screen (HSPI) | SCK 14, MOSI 13, MISO 12, CS 15, DC 2, backlight 21 |
| Touch XPT2046 (read in software) | CLK 25, MOSI 32, MISO 39, CS 33, IRQ 36 |
| microSD (VSPI) | SCK 18, MISO 19, MOSI 23, CS 5 |
| RGB LED (on = LOW) | red 4, green 16, blue 17 |
| Speaker amplifier | 26 |
| Light sensor | 34 |
| CN1 (GY-521) | SDA IO27, SCL IO22 (and 3.3V, GND) |
