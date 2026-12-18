# External buttons and rotary encoder

The onboard BOOT button is hard to reach once the board is in a housing.
The firmware supports up to two external panel buttons and a rotary encoder
with push switch. BOOT keeps working as before, everything can be fitted
together, and nothing changes if a part is not fitted.

(Rotary encoder: see [the section below](#rotary-encoder).)

| Button | Pin | Outside the menu | Inside the settings menu |
| --- | --- | --- | --- |
| BOOT (onboard) | - | tap: wake / next theme, hold 2 s: open menu | tap: change value, hold 1 s: next setting, hold 2.5 s: save and exit |
| **A** (external) | GP22 | same as BOOT | same as BOOT |
| **B** (external, optional) | GP21 | tap: open menu | tap: next setting (saves after the last one) |

Either button also dismisses the held final shot time.

## Recommended build: one button (A), optionally a second (B)

One small momentary push button on the side of the housing, wired between
**GP22** and **GND**. No resistor, no capacitor: the firmware turns on the
RP2040's internal pull-up and debounces in software (it also catches very
short taps with an interrupt).

Add button B on **GP21** only if you change settings often: it turns menu
navigation into "B = next page, A = change value" instead of short/long
presses.

## Where to connect

The pins are on the 2x10 **1.27 mm pitch** header **H2** on the back of the
board (the header on the RESET-button side). Pin numbers below are Waveshare's
official ones from the RP2040-LCD-1.28 pinout drawing. The GND pair is at the
end of H2 nearest the USB-C connector.

```
        H2 (back of board, 1.27 mm pitch, USB-C end at the top)
   pin 20  GND  [x]   [x]  GND       pin 19
   pin 18  VSYS [ ]   [ ]  ADC_AVDD  pin 17
   pin 16  GP23 [ ]   [ ]  BOOT      pin 15
   pin 14  GP22 [A]   [ ]  RUN       pin 13   <- RUN resets the board
   pin 12  GP21 [B]   [ ]  GP29      pin 11
   ...
```

So, counting from the GND end: GP22 is in the **4th row**, GP21 in the
**5th row**, both in the same column as the first GND.

```
   GP22 (H2-14) ────────┐
                        │   button A (normally open)
   GND  (H2-20) ────────┤
                        │   button B (optional)
   GP21 (H2-12) ────────┘
```

Both buttons share the one GND wire: each button has one leg on GND and the
other on its GPIO.

Careful:
- H2 pin 18 (2nd row) is **VSYS (5 V)**. A wire there instead of on GND would
  put 5 V on a GPIO when the button is pressed. Count rows from the GND end.
- H2 pin 13 (next to GP22) is **RUN**: a button there resets the board instead.
- GP23/GP24 are the IMU interrupt lines, GP25 is the backlight and GP29 is the
  battery ADC. Leave them.

Other free pins if you need them: GP0-GP5, GP13-GP16, GP26-GP28 (GP17-GP20
are taken by the rotary encoder, see below)
(GP4/GP5 are used by the optional water level sensor). Change
`EXT_BUTTON_A_PIN` / `EXT_BUTTON_B_PIN` in `include/config.h`; set a pin to
`-1` to disable it.

## Alternatives that use the same wiring

- **Reed switch + magnet**: glue a reed switch inside the wall and tap a
  magnet against the outside. No hole, but slower to use, and keep it away
  from the housing's mounting magnet.
- **TTP223 capacitive touch pad** behind a thin (1-2 mm) wall: no hole.
  Power it from 3.3 V (not VSYS, the RP2040 pins are not 5 V tolerant) and
  set `EXT_BUTTON_ACTIVE_LOW false`. Steam and water drops can trigger it.
- **Zero-firmware option**: H2 pin 15 is the BOOT line itself, so a button
  from H2-15 to GND behaves exactly like BOOT. It is the flash chip-select
  line, so keep that wire very short; the GPIO route above is safer.


## Rotary encoder

A rotary encoder with a push switch (EC11 style, about 12 mm, or a KY-040
module) is the most comfortable way to change settings: turn to change a
value in either direction, push for the next setting.

| Action | Outside the menu | Inside the settings menu |
| --- | --- | --- |
| Turn | first click wakes the screen, then each click = next / previous theme | change the value up / down (stops at the ends; theme and rotation go round) |
| Push | wake the screen / dismiss the final shot time | next setting (saves after the last one) |
| Hold push 1 s | open the settings menu | save and exit (shows "Save") |

A theme picked by turning is saved once the preview ends. During a shot the
encoder is ignored; afterwards a push or turn dismisses the final time.

### Encoder wiring

All encoder pins are in the **same row** of H2 as GND and buttons A/B, so
one connector strip covers everything. Count from the GND end:

| Row from GND end | H2 pin (Waveshare) | Signal | Bare encoder (EC11) | KY-040 module |
| --- | --- | --- | --- | --- |
| 1 | 20 | GND | middle pin of the 3-pin side **and** one switch pin | GND |
| 2 | 18 | **VSYS 5 V, do not use** | - | - |
| 3 | 16 | GP23 (IMU interrupt, leave free) | - | - |
| 4 | 14 | GP22 | (button A) | (button A) |
| 5 | 12 | GP21 | (button B) | (button B) |
| 6 | 10 | **GP20** = encoder A | outer pin of the 3-pin side | CLK |
| 7 | 8 | **GP19** = encoder B | other outer pin of the 3-pin side | DT |
| 8 | 6 | **GP18** = push switch | other switch pin (2-pin side) | SW |
| 9 | 4 | **GP17** = 3.3 V for the module | not used | + |

```
        H2 (back of board, 1.27 mm pitch, USB-C end at the top)
   pin 20  GND  [x]   [x]  GND       pin 19
   pin 18  VSYS [ ]   [ ]  ADC_AVDD  pin 17   <- VSYS is 5 V: never
   pin 16  GP23 [ ]   [ ]  BOOT      pin 15
   pin 14  GP22 [A]   [ ]  RUN       pin 13   <- RUN resets the board
   pin 12  GP21 [B]   [ ]  GP29      pin 11
   pin 10  GP20 [E-A] [ ]  GP28      pin 9
   pin  8  GP19 [E-B] [ ]  GP27      pin 7
   pin  6  GP18 [SW]  [ ]  GP26      pin 5
   pin  4  GP17 [+]   [ ]  GP25      pin 3    <- KY-040 "+" only
   pin  2  GP16 [ ]   [ ]  GP24      pin 1
```

Notes:
- **Bare encoder**: no resistors, no power wire. The firmware turns on the
  RP2040's internal pull-ups.
- **KY-040 module**: its "+" pin feeds the module's own pull-up resistors.
  Connect it to **GP17** (the firmware drives GP17 to 3.3 V). Do **not**
  connect "+" to VSYS: that is 5 V and the RP2040 pins are not 5 V tolerant.
  Do not leave "+" open either: CLK and DT would then be linked through the
  module's resistors and turns would be misread.
- Wrong direction? Swap the A and B wires (GP20/GP19), or set
  `ENC_REVERSE true` in `include/config.h`.
- One click changes the value by two? Set `ENC_STEPS_PER_DETENT 2`.
- To check the wiring: at power-up the boot screen (`fw r<N>`) shows
  "turn right"/"turn left" when you turn and "push OK" when you push.
- The pins are set in `include/config.h` (`ENC_A_PIN`, `ENC_B_PIN`,
  `ENC_SW_PIN`, `ENC_POWER_PIN`; `-1` disables one).
