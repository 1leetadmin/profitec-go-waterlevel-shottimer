# External buttons

The onboard BOOT button is hard to reach once the board is in a housing.
The firmware supports up to two external panel buttons. BOOT keeps working
as before, and nothing changes if no button is fitted.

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

Other free pins if you need them: GP0-GP5, GP13-GP22, GP26-GP28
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
