# E61 shot timer, CYD edition

Guition **ESP32-2432S028** "Cheap Yellow Display" (2.8" 320x240 touch screen,
ESP32, RGB LED, speaker socket, light sensor) + a **GY-521** (MPU6050)
vibration sensor on its CN1 plug. Nothing else to wire.

* Code: `cyd/` (its own PlatformIO project, env `cyd`). The `esp32/` (ST7735)
  and RP2040 builds are untouched.
* Wiring: `doc/CYD_WIRING.md`. Flashing: `doc/CYD_FLASHING.md`.
* Releases: GitHub releases tagged `cyd-r<N>` (pre-releases, never "latest").

**Status: everything compiles and CI builds it, but none of it has run on real
hardware yet.** See "Untested" at the bottom.

## The 20 additions (same as the ESP32 build)

| # | Addition | On the CYD |
|---|---|---|
| 1 | Shot history, last 50 kept through power-off | **Log** tab: scroll with the arrows or drag, tap a shot for bean/grind |
| 2 | Daily stats | **Stats** tab, plus a bar chart of the last 20 shots |
| 3 | Recipe presets (Espresso, Ristretto, Lungo, Custom) | **Home**: tap the left/right half of the recipe card |
| 4 | Live vibration graph during the shot | right side of the shot screen (and the web page) |
| 5 | Shot quality score (experimental) | shown after each shot |
| 6 | Flush vs shot (runs under 12 s = flush) | built |
| 7 | Auto-calibration wizard | **Setup > Auto-calibrate** |
| 8 | 50 Hz pump fingerprint filter (experimental, off) | **Setup > Pump filter** |
| 9 | Warm-up timer, READY after 25 min | Home |
| 10 | Standby clock (NZ time) and "last shot 2 h ago" | Home (clock needs Wi-Fi) |
| 11 | Backflush reminder every 50 shots | **Service** tab (orange dot on the tab when due) |
| 12 | Descale / gasket reminders, lifetime counter | Service tab |
| 13 | Night dimming and sleep | Setup; the first touch only wakes the screen |
| 14 | Themes, colour zones, rotation, Headshot Coffee boot logo | tap the Home clock to change theme |
| 15 | Wi-Fi setup hotspot "E61-Timer" | **Wi-Fi** tab |
| 16 | Web dashboard | http://e61timer.local |
| 17 | CSV download | web page, History |
| 18 | Bean and grind log | web page |
| 19 | Wireless firmware updates | web page, System |
| 20 | ntfy phone notifications (off until a topic is set) | web page, Settings |

## New on the CYD

* **Touch screen** instead of the knob. Tabs along the bottom: Home, Stats,
  Log, Service, Wi-Fi, Setup.
* **RGB LED** (back of the board) as a status light: breathing orange while
  warming up, soft green when ready, the zone colour (green/orange/red) during
  a shot, blue for the Wi-Fi hotspot, purple blink when service is due. Off
  while the screen sleeps. **Setup > Status LED / LED brightness.**
* **Speaker beeps** (needs a small 8 ohm speaker on the 2-pin "SPEAK" socket):
  short beep when a shot starts, double beep at the target time, a beep at the
  end, a chime when the machine is READY. Silent during night hours.
  **Setup > Beeps** (Off / Quiet / Loud), **Test beep**.
* **Auto brightness** from the light sensor next to the screen. Off by default.
  **Setup > Auto bright**: "On" if a darker room should dim the screen; if it
  does the opposite, pick "On (rev)". The edit screen shows the live sensor
  reading.

## Using the touch screen

| Where | Tap | Notes |
|---|---|---|
| Home, recipe card | left half = previous recipe, right half = next | |
| Home, clock | next theme | |
| Log | arrows scroll, tap a row for its details | drag up/down also scrolls |
| Service | **Done**, then **Sure?** within 3 s | resets that reminder |
| Wi-Fi | **Start setup hotspot** | |
| Setup | tap a row to change it | |

Changing a setting opens a big **-** / **+** screen (hold to repeat), **OK** to
go back. Settings are saved when you leave the Setup tab, or after a minute
without touching. During a shot the timer fills the screen; after the shot the
result stays 15 s, a tap closes it.

## First start

1. The boot logo shows for 3 s. If taps land in the wrong place, **hold a
   finger on the screen during the logo** (1.5 s) to start the touch
   calibration: press the centre of three crosses with a fingernail or stylus.
   (Also Setup > Touch calibrate, or `touchcal` on the USB console.)
2. Colours look wrong (negative image, or blue where it should be orange)?
   Setup > **Panel**. Boards with both micro-USB and USB-C usually have an
   ST7789 panel: try **ST7789** first (default), then **ST7789 alt**; boards
   with one micro-USB port have an **ILI9341**. **Invert colours** and **Swap
   red/blue** fine-tune it.
3. Mount the sensor, then Setup > **Auto-calibrate**: hands off for 6 s, then
   flush the group about 5 s, then **Save**.

## Changes in cyd-r4 (fixes 1 to 6)

1. **Colour zones follow the target.** New default "Around the target":
   while running, green until 3 s before the target, orange from 3 s before
   to 3 s after (the "stop now" window), red only after that. Finished shots
   are coloured by how close they were: green within 3 s of the target, orange
   within 6 s, red further off. Your old fixed zones (green to 20 s, orange to
   25 s) are still there: Setup > **Zone style > Fixed**. **Zone window**
   changes the 3 s.
2. **The timer shows straight away** when the pump starts, counting from the
   first vibration. If it was only a knock it disappears again after the
   start delay.
3. **Sensor drop-out**: if the GY-521 stops sending mid-shot, the shot is
   closed (with a "Sensor lost" message and a beep) instead of counting on.
4. **Sensor wake-up**: once a second the timer checks that the GY-521 is
   still awake and set up; after a power dip it is set up again by itself.
   `status` on the USB console shows how often that happened.
5. **Settings survive updates**: new settings are added at the end and older
   saved settings load into the start, so an update keeps your threshold,
   touch calibration and Wi-Fi.
6. **Boiler refills vs shots**: runs over 60 s count as refills
   (Setup > **Refill over**). Shorter refills can't be told apart by length
   alone, so after each run you can tap **Make flush** / **Make shot** (also
   in the Log), and with **Learn refills** on the timer learns the vibration
   of your refills from those corrections: after two corrected refills and
   three shots it starts sorting them by itself. This is a best guess: a
   refill that vibrates just like a shot will still be logged as a shot, so
   check the Log now and then. **Delete** removes a wrong entry.

## How a shot is detected

Exactly as in the ESP32 build: 500 accelerometer samples a second, worked out
every 100 ms into "how much is the machine shaking" (largest per-axis standard
deviation, m/s^2) and "how much of that is at 50/100 Hz" (the vibe pump's own
rhythm).

## Safety and small fixes after cyd-r5

* Wi-Fi updates, backup, restore and changing a password always need a password.
* Wi-Fi updates check that the file is for the CYD.
* The screen flashes from 25 s by default (**Setup > Alert at**, 0 = off). It
  is one setting for every recipe, so Lungo flashes from 25 s too.
* The number holds still when the pump stops, instead of running on for the
  stop delay and jumping back.
* The warm-up timer carries on after a restart or update (not a power cut).
* "Green until" can't end up later than "Orange until".
* Searching for Wi-Fi networks no longer freezes the timer.

PC tests of the shot logic (no board needed): `cyd/hosttest/run.sh`.

## USB serial console

115200 baud. `help`, `status` (GY-521, light sensor, free memory), `vib on`,
`thresh 0.4`, `panel 0-2`, `invert 0|1`, `rotation 0|1`, `touchcal`, `beep`,
`wifi <name> <password>`, `factory`.

## Untested

None of this has run on a real CYD yet. The parts
most likely to need a tweak:

* **Panel type and colours** on your two-USB board (ST7789 vs ILI9341,
  inversion, red/blue order). All switchable on the screen and the console.
* **Touch accuracy** before calibration (the defaults are the usual CYD
  numbers; calibration fixes any board).
* **Light sensor direction and range** (hence "On" and "On (rev)").
* **Speaker loudness** ("Quiet" uses a low duty cycle; depends on the speaker).
* **GY-521 on CN1**: same sensor code as the ESP32 build, but on the CYD's
  IO27/IO22 instead of 21/22. The Home screen says "No vibration sensor" if it
  doesn't answer.
* **Threshold**: depends on where the sensor is mounted, so run
  Auto-calibrate once it's fixed in place.
