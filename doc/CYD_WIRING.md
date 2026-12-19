# CYD wiring

Board: Guition **ESP32-2432S028** ("Cheap Yellow Display"). The screen, touch,
RGB LED, light sensor and speaker amplifier are already on the board. You only
connect a vibration sensor, and optionally a speaker. **Untested on hardware.**

Pick **one** vibration sensor: **A** (GY-521) or **B** (RP2040 sensor node).
Both use the same 4-pin plug, **CN1**.

## The CN1 plug

CN1 is a small 4-pin JST 1.25 mm socket on the edge of the board. Most CYDs
come with a matching cable. The pin names are printed next to it:

| CN1 pin | Name on the board | Used for |
|---|---|---|
| 1 | GND | ground |
| 2 | IO22 | GY-521 SCL (option A) / spare (option B) |
| 3 | IO27 | GY-521 SDA (option A) / data **from** the RP2040 (option B) |
| 4 | 3.3V | powers the GY-521 (option A only) |

Go by the printed names, not by cable colours: the colours on these cables
differ from batch to batch.

## Option A: GY-521 (MPU6050)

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
* Setup > Sensor: **Auto** or **GY-521**. The Home screen shows "No vibration
  sensor (GY-521)" if it doesn't answer.

## Option B: RP2040 sensor node (Waveshare RP2040-LCD-1.28)

The round board's screen is dead but its motion sensor (QMI8658) works. It runs
the small sensor-node program (`e61-cyd-sensor-node.uf2`, see
`doc/CYD_FLASHING.md`) and sends its readings to the CYD over one wire.

| RP2040-LCD-1.28 (header H1) | CYD CN1 |
|---|---|
| **H1 pin 2 = GP0** (data out) | **IO27** |
| **H1 pin 20 = GND** | **GND** |
| H1 pin 4 = GP1 | IO22 (optional, not used yet) |
| nothing | 3.3V: **leave unconnected** |

* **Two wires are enough**: GP0 to IO27, and GND to GND. The ground wire is
  required: without it the data makes no sense.
* **Power the RP2040 board from its own USB-C** (any phone charger). Don't
  connect the CYD's 3.3V pin to it: the round board has no 3.3 V input pin on
  its headers.
* H1 is the 1.27 mm header on the left side (USB-C at the top, see
  `firmware/rp2040-lcd-1.28-pinout.png` in the project files). The pin numbers
  are Waveshare's. **Check GND with a multimeter before you connect**: H1 pin
  20 normally beeps to the metal shell of the USB-C socket. GP0 is on the same row,
  at the other end (pin 2).
* The motion sensor is on the round board itself, so **mount the whole round
  board firmly on the machine body**, like the GY-521. Run the cable to the
  CYD.
* Setup > Sensor: **Auto** (when no GY-521 is plugged in) or **Sensor node**.
  The Home screen shows "No vibration sensor (sensor node)" until data
  arrives. `status` on the CYD's USB console shows the frame count.
* Keep the data cable short-ish (up to about 1 m is fine at this speed).

## Speaker (optional)

Any small 8 ohm speaker (0.5 to 2 W, for example a 28 mm or 40 mm round one)
on the 2-pin socket marked **SPEAK** (JST 1.25 mm). Polarity doesn't matter.
Setup > Beeps, Test beep.

## Power

The CYD needs 5 V through either USB socket (micro-USB or USB-C), 1 A is
plenty. If the timer runs off a USB supply inside the machine, keep it away
from the steam and hot water lines.

## Pins used on the board (for reference)

| Function | GPIO |
|---|---|
| Screen (HSPI) | SCK 14, MOSI 13, MISO 12, CS 15, DC 2, backlight 21 |
| Touch XPT2046 | CLK 25, MOSI 32, MISO 39, CS 33, IRQ 36 |
| RGB LED (on = LOW) | red 4, green 16, blue 17 |
| Speaker amplifier | 26 |
| Light sensor | 34 |
| CN1 | IO27, IO22 (and 3.3V, GND) |
