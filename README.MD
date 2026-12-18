# Waterlevel-indicator and shot-timer for the Profitec GO

<p align="middle">
  <img src="doc/images/display_front.jpg" width="30%"/>
  <img src="doc/images/display_side.jpg" width="30%"/> 
  <img src="doc/images/sensor.jpg" width="30%"/>
</p>


A modern display mod for espresso machines with vibrationpumps. Includes a shot-timer and waterlevel-indicator. Uses an accelerometer to detect vibrations for waking-up the display and timing shots. Measures and displays the waterlevel based on a contactless ultrasonic sensor. Attaches to the machine via a magnet for easy repositioning. The mod was originally developed and tested for the Profitec GO, however, other machines with vibrationpumps might work as well.

## Features
|Tap wake|Portafilter wake|Timer|
|---|---|---|
|![](doc/images/demogif_wake_tap.gif)|![](doc/images/demogif_wake_portafilter.gif)|![](doc/images/demogif_timer.gif)|

- contactless waterlevel measurement
- easy repositioning via magnetic attachment
- automatic wake when interacting with the machine
- automatic shot-timer
- non-destructive installation, minimal wiring outside the machine
- adjustable colors, sensitivity, etc...
- optional greeting messages when water sensor is not used

## Hardware Options

### Standard Build (with water level sensor)
Follow the complete [building manual](doc/manual/manual.pdf) for the full installation including water level sensor, wiring, and internal power supply.

### Simplified Build (timer-only, no soldering)
If you only want the shot-timer functionality and want to avoid soldering, you can use the [3D-printable case from MakerWorld](https://makerworld.com/en/models/2165007-espresso-coffee-shot-timer-rp2040-no-soldering#profileId-2347518) which allows:
- Powering the RP2040 via USB Type-C (no internal wiring needed)
- No soldering required for basic timer functionality
- Display shows coffee-related greeting messages instead of water level
- Option to still connect the water level sensor if desired later

To use timer-only mode, set `ENABLE_WATER_SENSOR` to `false` in [include/config.h](include/config.h). When disabled, the system will display random coffee-themed greetings instead of the water level indicator.

## Disclaimer and warning
Recreating this project involves handling dangerous things like soldering irons, 3D-printers and mains voltage. For legal reasons, handling these things should only be done by an expert. I am not responsible for any damage to you, your machine or your surrounding. Read through the complete [manual](doc/manual/manual.pdf) to decide if you feel comfortable building the mod and if it is worth the effort to you.

## Required Tools
- 3D-printer
- soldering iron
- connector crimping kit (see BoM)

## Building Instructions
The building manual can be found [here](doc/manual/manual.pdf)

## Usage notes and configuration
I unfortunately don't have a second machine to test how well the settings transfer to different machines, so here are some hints on how to dial in things like detection sensitivity and timings. All relevent parameters (**highlighted in bold**) can be adjusted in [include/config.h](include/config.h). Shot detection can also be tuned on the device without reflashing, see below. For other parameters you need to reflash the firmware after making any changes. Refer to the manual on how to flash the firmware. **Never connect to the display via USB when the display cable is plugged in to avoid damage to your computer.** The 5V lines of the USB port and the display cable are connected!

### Tuning shot detection on the device (vibration pumps, E61 machines)
These shot settings can be changed without reflashing, and are saved to flash so they survive power cycles:

| Setting | Default | What it does |
|---|---|---|
| Threshold | 0.50 | Minimum vibration (standard deviation of acceleration, m/s²) that counts as "pump running". Lower = more sensitive. Also used for waking the display. Goes from 0.02 to 3.00: rotary pumps are quiet and usually need 0.03 to 0.15, vibration pumps (Rocket, Profitec GO) 0.3 to 1.0. |
| Alert at | 25 s | From this second on the whole screen flashes (colours inverted, full brightness) until the shot ends. Off, or 10 to 60 s. |
| Start delay | 2.0 s | Vibration has to last this long before the timer starts. Filters out bumps such as locking in the portafilter. The shot is still timed from the first vibration. |
| Stop delay | 1.0 s | Vibration has to be gone this long before the shot is over. Bridges short dips in the signal. The final time is taken at the last vibration, so this does not add to the shot time. |

**On the device (BOOT button):** hold BOOT for 2 seconds to open the menu.
If BOOT is hidden inside an enclosure, wire a push button between **GP22** and **GND** on header H2; it works exactly like BOOT. See [doc/BUTTONS.md](doc/BUTTONS.md).
- Tap BOOT to step to the next value (wraps around).
- Hold BOOT about 1 s (the screen shows `next`) and let go to go to the next setting. Holding it on the last setting saves and exits ("Saved").
- Keep holding BOOT for 2.5 s (the screen shows `Save`) to save and exit from any page.
- Page order: Rotation, Theme, Threshold, Alert at, Start delay, Stop delay, Green until, Orange until, Ring full at.
- If nothing is pressed for 30 seconds the menu closes without saving ("Cancelled").
- The threshold page shows the live vibration level (`now 0.xx`) in green when it is above the threshold. Pull a blank shot and pick a threshold well below the green reading while the pump runs, and above the grey reading at idle.

A short tap on BOOT outside the menu wakes the display; if the display is already on it switches to the next theme.

**Display rotation** (first page of the menu, 1/8 "Rotation"): tap to cycle `0`, `90`, `180`, `270`, `Auto A`, `Auto B`. The screen turns as you tap, so pick the one that reads upright, then hold BOOT 2.5 s to save. The rotation does not follow the board by itself unless `Auto A` or `Auto B` is chosen. Only the picture turns; shot detection uses all three IMU axes and is not affected.

Auto-orient turns the picture by itself when the board is turned (for example a different mounting on another machine). To set it up:
1. Pick the fixed rotation that reads upright and save.
2. Open the menu again, choose `Auto A` and save. The current rotation and the direction of gravity are stored as the reference.
3. Turn the board a quarter turn and wait about 10 seconds. If the picture turns the wrong way (upside down instead of upright), choose `Auto B` the same way.

Auto-orient only looks at gravity after the pump has been quiet for 5 s, ignores samples with vibration, filters heavily and waits for a new position to hold for 3 s, so it never turns during a shot. It needs the board standing up (not lying flat); when it is nearly flat the rotation is kept. Tuning values are the `ORIENT_*` defines in [include/config.h](include/config.h).

**At power-up** the screen shows the build (`fw r<N>`, matching GitHub release `firmware-<N>`) and the active rotation for 3 s. Pressing BOOT (or an external button) during that time shows `button OK`, which confirms the button is detected.

**Over USB serial** (any serial monitor, e.g. `pio device monitor`): type `help`. Commands: `show`, `thresh 0.6`, `start 1500`, `stop 1000`, `save`, `defaults`, `monitor` (prints every vibration measurement while you run the pump), `rotate 90` / `rotate autoa` / `rotate autob`, `orient` (shows the gravity reading). Values set over serial apply right away but are only kept after `save`.

The defaults come from **DEFAULT_VIB_THRESH**, **DEFAULT_START_DEBOUNCE_MS** and **DEFAULT_STOP_DELAY_MS** in [include/config.h](include/config.h).

Hints for heat exchanger machines with a vibration pump (e.g. Rocket Appartamento, VBM Domobar): the boiler autofill also runs the pump. If an autofill starts the timer, raise the start delay above the length of a typical autofill on your machine.

My method of deciding on the threshold: you should be able to wake the display by slamming your fist on the surface on which the machine is standing on but it should not wake when placing a glass of water on that surface.

### Adjusting waterlevel and warning threshold
A fill level of 0 percent is shown if the sensor reports a distance of **LEVEL_MAX_DIST_MM** millimeters or more. A fill level of 100 percent is shown if the sensor reports a distance of **LEVEL_MIN_DIST_MM** millimeters or less. You can configure these two values to account for different watertank depths. The percentage below which the color of the ring will change to orange is configured with **LEVEL_BAD_PERC**.

### Shottimer
The shottimer is displayed after the start delay (see above), which is on purpose: it prevents the timer activating every time someone interacts with the machine. The time passed during the start delay is included in the shot time. There is also the option to adjust *how many milliseconds one timer second has* via **TIMER_INCREMENT_MS**. I noticed that the timer on my machine seems to count a bit faster than a full second and verified that with the stopwatch of my smartphone. So you have that option to sync it with your machine timer.

### Configuring water level sensor and timer
You can configure the system to work with or without a water level sensor:

**Water sensor enabled** (`ENABLE_WATER_SENSOR = true`): 
- Displays water level percentage with colored ring indicator
- Requires water level sensor to be connected
- Shows "?" if sensor is disconnected or malfunctioning

**Water sensor disabled** (`ENABLE_WATER_SENSOR = false`):
- Shows random coffee-themed greeting messages (e.g., "You are my specialty", "Espresso yourself")
- No water level sensor needed
- Ideal for simplified/USB-powered builds
- Timer functionality still works normally

The shot-timer function can be independently controlled with **ENABLE_TIMER**. Set it to false if you don't want the timer feature.

### Timer colour zones and themes
While a shot runs, the ring and/or digits change colour by elapsed time:
- **green** from 0 s until *green until* (default 20 s)
- **orange** until *orange until* (default 25 s)
- **red** after that. The ring is full at *ring full at* (default 30 s).

All three limits are pages in the BOOT settings menu and serial commands
(`green`, `orange`, `target`), and are saved to flash.

Themes (short tap on BOOT while the screen is on cycles to the next one and
shows a sample; the choice is saved):

|#|Name|Look|
|---|---|---|
|0|Classic|Thick ring in zone colour, white digits|
|1|Zones|Thick ring, coloured digits, dots outside the ring mark where orange/red start and where the ring is full|
|2|Digits|No ring, just big coloured digits|
|3|Night|Thin ring, dim amber/red palette, backlight at 25%|
|4|Mono|Thin white ring and digits, zone dots only|

After the pump stops, the final time stays on screen for 15 s
(`SHOT_RESULT_HOLD_MS`); a tap on BOOT or the next shot clears it.

## Bill of materials (BoM)

The following items are necessary to build the waterlevel indicator. Items marked with a (*) at the beginning do not need to be the exact listed item but may be replaced with something else. Sourcing links are included for people based in germany (those are the shops where I got the items from).

|Item|Amount|Description|Comment|Sourcing (DE)|
|---|---|---|---|---|
|Waveshare RP2040-LCD-1.28|1|3-in-1 display, IMU and microcontroller|-|[BerryBase](https://www.berrybase.de/rp2040-mcu-board-1-28-zoll-runde-lcd-beschleunigungssensor-und-gyroskop)|
|DFRobot A02YYUW|1|waterproof ultrasonic sensor to measure waterlevel|-|[BotLand](https://botland.de/ultraschall-abstandssensoren/15717-ultraschall-abstandssensor-a02yyuw-3-450cm-wasserdicht-dfrobot-sen0311-5904422377984.html)|
|4-core wire|~1m|wire between display, sensor and power supply|I recommend using any old USB cable which you don't need anymore. For the Profitec Go, the wire diameter has to be smaller than 6mm to fit through one of the holes in the bottom of the machine!|-|
|M3 screw|1|required to screw the two 3D-printed parts together|12mm length|-|
|M3 Nut|1|required to secure the M3 screw|-|-|
|*Meanwell LPV-20-5|1|power supply to convert mains voltage to 5V|any small 5V power supply capable of delivering more than 0.5W should work, make sure they have fault-protection and have sufficient IP classification. This one is overkill with 15W but leaves headroom for future mods|[Reichelt](https://www.reichelt.de/led-trafo-15-w-5-v-dc-3000-ma-mw-lpv-20-5-p185792.html?&trstct=pos_14&nbc=1)|
|*Disc neodym magnet 12mm x 5mm|1|-|a smaller magent also works as long as it is strong enough. The magnet compartment is 12mm in diameter and 5mm high.|[Maqna](https://www.maqna.de/neodym-scheibenmagnet-13x5mm-vernickelt-grade-n45)|
|*Tesa Powerbond doublesided tape|~15cm|used for mounting the ultrasonic sensor and 5V power supply to the machine|other doublesided tape works too, make sure it has some thickness to it, since the bottom surface of the sensor is slightly recessed|[Hornbach](https://www.hornbach.de/p/tesa-powerbond-montageband-ultra-strong-1-5m-x-19mm/8643115/)|
|*Dupont 2-Pin Male and Female connectors|2|connects the display unit to the sensor and power supply|4x 1-pin is also possible. Only the 1-pin and 2-pin connectors fit through the holes in the bottom of the Profitec GO (~6mm diameter). Note: the linked product includes the required crimping tools and also the JST-XH connectors listed next|[Amazon](https://www.amazon.de/SOMELINE%C2%AE-Crimpzange-Stecker-JST-XH-EI-Serie/dp/B0C8N8JBDC/ref=sr_1_3?__mk_de_DE=%C3%85M%C3%85%C5%BD%C3%95%C3%91&crid=3J1K71LNK2FDV&dib=eyJ2IjoiMSJ9.pArUK_eGty1pAgamqIY4_BHLJO1GMTUpvBCKUM6AajcX0ukeQaeLbxZTvJBAs86amfG5XtzwkAoNbBgEeIc5P0AreLSgwFRoLUT5_rjJkrtYyds6TmB06oM81KUYJ0z-ANbTlGseP2Wnnz54JKPoMP5xAROhVmjchvUUhs9nUkRk5gD6pNmIGrcszs6fYatRbKhPy3f6j97A1tpQAMwPtl34kOTrETaFiA0MgZWvaIdlv-E2zAWOIiZD48I_HoaKaaoXz4pE82fpEx_Ywy7sNCCHhJLpBkRttwkq1zJLzNs.26g--6kJexrT3M9r00q73i490hw2o_FcewUZZjJ7lT4&dib_tag=se&keywords=someline%2Bdupont&qid=1719741155&sprefix=someline%2Bdupont%2Caps%2C71&sr=8-3&th=1)|
|*JST-XH 4-Pin Male and Female connectors|2|connectors for display unit and sensor unit|other 4-pin connectors are also possible, but the 3D-printed parts are designed to house a JST-XH 4-Pin Female port.|see Dupont connectors|
|*JST-XH 2-Pin Male and Female connectors|1|connector for wiring harness and power supply|other 2-pin connectors are also possible|see Dupont connectors|
|*Wago 221-413 splicing connector|2|used to hook into the 230V line and connect the 5V power supply|it is also possible to instead build Y-splitters with connectors that are compatible with your machine to have a non-destructive installation|[Hornbach](https://www.hornbach.de/p/wago-221-413-compact-verbindungsklemme-0-14-4mm-3-leiter-hebelklemme-12-stueck/10593116/)|

Apart from the items listed above, you will need common consumables like **shrink tubing, solder and 3D-printer filament**.

It is also possible to connect the display, sensor and power supply by directly soldering the wires together if you do not want to buy and crimp any connectors. In this case, you won't be able to detach the display or sensor without cutting the wires.

### Support me
If you want to give something back, you can download the **.stl** models for 3D-printing from my [Printables project](https://www.printables.com/de/model/931582-profitec-go-waterlevel-indicator-with-shot-timer) to help me fill my Prusameters. Thank you :)