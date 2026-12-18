# External buttons

The onboard BOOT button is hard to reach once the board is in a housing.
The firmware supports up to two external panel buttons. BOOT keeps working
as before, and nothing changes if no button is fitted.

| Button | Pin | Outside the menu | Inside the settings menu |
| --- | --- | --- | --- |
| BOOT (onboard) | - | tap: wake / next theme, hold 2 s: open menu | tap: change value, hold: next setting |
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

The pins are on the 2x10 **1.27 mm pitch** female header **H2** on the back
of the board. Pin numbers below are Waveshare's, from the official pinout
image (RP2040-LCD-1.28-details-3.jpg on the Waveshare wiki).

Holes counted from the GND end of H2:

| Hole from GND end | Inner row (towards the chip) | Outer row (board edge) |
| --- | --- | --- |
| 1 | **GND** (20) | GND (19) |
| 2 | VSYS 5 V (18) - avoid | ADC_AVDD 3.3 V (17) |
| 3 | GP23 IMU INT1 (16) | BOOT (15) |
| 4 | **GP22 = button A** (14) | RUN, resets the board (13) |
| 5 | **GP21 = button B** (12) | GP29 battery ADC (11) |
| 6-10 | GP20 ... GP16 | GP28, GP27, GP26, GP25, GP24 |

```
   GP22 (H2-14) ───────┐
                       │   button A (normally open)
   GND  (H2-20) ───────┤
                       │   button B (optional)
   GP21 (H2-12) ───────┘
```

Both buttons share the one GND wire: each button has one leg on GND and the
other on its GPIO.

Check before wiring, with a multimeter:
1. Board unplugged: both GND holes (hole 1, both rows) beep against the
   metal shell of the USB-C socket.
2. USB plugged in: hole 2 of the inner row reads about 5 V to GND, hole 2 of
   the outer row about 3.3 V. That tells you which row is which.

Careful:
- Hole 2 of the inner row is **VSYS (5 V)**. A button there would put 5 V on
  a GPIO. Use single pins rather than one strip so nothing can shift a hole.
- RUN resets the board. GP23/GP24 are the IMU interrupt lines and GP29 is the
  battery ADC. Leave them.

Other free pins if you need them: GP0-GP5, GP13-GP20, GP26-GP28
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
- **Zero-firmware option**: H2-15 is the BOOT line itself, so a button
  from BOOT (H2-15) to GND behaves exactly like BOOT. It is the flash chip-select
  line, so keep that wire very short; the GPIO route above is safer.
