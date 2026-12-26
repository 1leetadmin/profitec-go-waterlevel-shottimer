# E61 shot timer, CYD edition

Guition **ESP32-2432S028** "Cheap Yellow Display" (2.8" 320x240 touch screen,
ESP32, RGB LED, speaker socket, light sensor) + a **GY-521** (MPU6050)
vibration sensor on its CN1 plug. Nothing else to wire.

* Code: `cyd/` (its own PlatformIO project, env `cyd`). The `esp32/` (ST7735)
  and RP2040 builds are untouched.
* Wiring: `doc/CYD_WIRING.md`. Flashing: `doc/CYD_FLASHING.md`.
  Fitting it to the machine (Rocket and VBM): `doc/CYD_INSTALL.md`.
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
| Home, **Start** | starts the timer by hand | runs until you tap **Stop** |
| Home, **Cool** | cooling-flush timer | counts from when the pump starts |
| During a shot | anywhere = **first drip**, **Stop** = end it now | |
| After a shot | **Sour / Good / Bitter**, **Weight**, **Make flush**, **Delete**, **Done** | stays until a tap or the next shot |
| Log | arrows scroll, tap a row, **Open** = graph and details | drag up/down also scrolls |
| Service | **Done**, then **Sure?** within 3 s; **Guide** = backflush guide | |
| Wi-Fi | **Start setup hotspot** | shows the hotspot name and password |
| Setup | tap a row to change it; **Show** switches Basic / All | |

Changing a setting opens a big **-** / **+** screen (hold to repeat), **OK** to
go back. Settings are saved when you leave the Setup tab, or after a minute
without touching.

## First start

On the very first start (and after Setup > **Walkthrough**) a five-step
walkthrough asks about the screen colours, touch, the machine, the sensor
(live bar: flush and watch it jump) and Wi-Fi (scan a QR code to join the
hotspot). **Skip all** leaves it. The steps below are the same by hand.

1. The boot logo shows for 3 s. If taps land in the wrong place, **hold a
   finger on the screen during the logo** (1.5 s) to start the touch
   calibration: press the centre of three crosses with a fingernail or stylus.
   (Also Setup > Touch calibrate, or `touchcal` on the USB console.)
2. Colours look wrong (negative image, or blue where it should be orange)?
   Setup > **Panel**. The default is **ILI9341** (no inversion), which is
   confirmed correct on Peter's two-USB board. If yours looks wrong, try
   **ST7789**, then **ST7789 alt**. **Invert colours** and **Swap red/blue**
   fine-tune it. Each change asks you to confirm it (see `CYD_UPDATES.md`).
3. Setup > **Machine**: pick Rocket or VBM (names can be changed on the web
   page). Each machine keeps its own calibration.
4. Mount the sensor (`doc/CYD_INSTALL.md`; use Setup > **Signal meter** to
   find the best spot), then Setup > **Auto-calibrate**: hands off 6 s, run
   the grinder if it is near (or **Skip**), then three short flushes, then
   **Save**.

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

## New in cyd-r5: the 50 improvements

One firmware for both machines. Each timer is set to its machine (Setup >
**Machine**), and then calls itself after it: hotspot **E61-Rocket-XXXX**,
address **http://e61-rocket.local** (VBM: e61-vbm), so two timers on one
Wi-Fi don't clash. The XXXX is the end of the board's serial number.

Detection
* **Per-machine calibration** (23): threshold, pump filter, learned shot and
  refill levels and drift baseline are kept per machine.
* **Calibration wizard** (24, 25): quiet, then the grinder (optional), then
  three pump runs. It uses the weakest run, tells you if the runs differ a lot
  (sensor loose), sets the threshold above the grinder, and switches the 50 Hz
  pump filter on if the grinder is as strong as the pump.
* **Separate start and stop levels** (26): a shot starts above the threshold
  and only ends below **Stop at** (70 % of it), so it doesn't flicker.
* **Signal meter** (27, 8): Setup > Signal meter, live bar, peak and a 10 s
  graph, plus "pump/quiet x" (bigger = better spot). Use it while trying
  sensor positions.
* **Manual Start / Stop** (28) on Home and the shot screen.
* **First drip** (29): tap the screen when the first drop falls.
* **Drift warning** (30): if three shots in a row vibrate 35 % differently
  from usual, Home says "Pump feels different: check sensor". Re-calibrating
  or Setup > Reset drift clears it.
* **Raw vibration recorded** (31): every run is recorded (10 values a second).

Screen
* **Huge digits** (32), **Count down** (33), **Beep before** the target (34,
  default 3 s), result kept **until a tap or the next shot** (35, flushes go
  after 5 s; **Keep result** sets a time instead).
* After a shot (36 to 39): **Make flush**, **Delete**, **Sour / Good /
  Bitter**, **Weight** (shows the ratio), and a grind hint: sour or fast =
  finer, bitter or slow = coarser, sour and slow = check dose/puck prep,
  bitter and fast = check for channeling.
* **Cooling flush** (40) and **Backflush guide** (41, Service > Guide; counts
  the on/off cycles with beeps, detection paused, marks the backflush done).
* **Setup Basic / All** (42).

Data and reliability
* **Backup / restore** (43): web page > System. One file with settings, both
  machines' calibrations, recipes, beans, counters and the shot log. Restore
  it onto the second timer to copy everything, then pick its machine. Touch
  calibration and hotspot password stay per board.
* **microSD** (44, 45): with a card in the CYD's slot, every shot goes into
  `e61/shots.csv` and each run's graph into `e61/runs/<n>.csv`. Without a
  card the last ~20 graphs are kept on the board. Log > Open and the web
  History show the graph.
* **Beans** (46): web page > Beans: 6 bags with roaster, roast date, size.
  Pick the bag on the web or Setup > Bean bag; shots get the bean and days off
  roast, and the dose used is counted ("about 12 shots left").
* **Hotspot password** (47): random 8 characters per timer, shown on the
  Wi-Fi tab; change it on the web page.
* **No update during a shot** (48): the upload is refused while a shot runs.
* **Automatic rollback** (49): new firmware must run for 60 s; if it crashes
  or hangs before that, the next restart goes back to the previous version.
* **Home Assistant** (50): web page > Settings > Home Assistant (MQTT). With
  the MQTT integration in Home Assistant (e.g. the Mosquitto add-on) the timer
  appears as a device: state, live shot time, last shot, score, taste, shots
  today and total, average, vibration, warmed up, service due, drift.

### Bluetooth (checked, not built)

The firmware now uses 77 % of the app space and the screen buffer alone takes
75 KB of RAM. Bluetooth would need about 250 KB more flash (NimBLE) and
40 to 50 KB of RAM next to Wi-Fi, the screen and the ntfy TLS connection. It
could just about fit with the lighter NimBLE stack, but RAM would be tight
enough to risk crashes during a shot, so it is left out. The useful reason to
add it would be reading a Bluetooth scale for the weight; for now the weight
is typed in after the shot. Home Assistant goes over Wi-Fi (MQTT) instead.

## New in cyd-r7: shot screen and everyday UI

Shot screen (Setup > **Shot face**, **Theme**, and the advanced rows):

1. **Ring** that fills towards the target, with a tick at the target and a
   thin red ring for time past it.
2. **Pre-infusion and extraction** shown apart once you tap the screen at the
   first drip (the timer can't feel the drip itself, and an E61's pre-infusion
   isn't a separate pump phase, so the tap is what splits the two). Also on
   the result screen, in the log and on the web page.
3. **Best shot's graph** (grey) behind the live one: the highest-scoring
   earlier shot of the same recipe on the same machine (a "Good" taste
   counts extra). Setup > Best shot graph.
4. **Flash at target**: the whole screen flashes in the zone colour for two
   seconds, twice a second. Setup > Flash at target.
5. **Last shot's time** in small digits while brewing. Setup > Last shot time.
6. **Minimal** face: only the seconds. Tap = first drip, hold = stop.
7. **E61 gauge** face: an analogue dial with the colour zones, a needle and a
   target mark, scale 0 to 1.5 x the target.

Everyday:

8. **Swipe** left or right to change tabs.
9. **Walkthrough** on first start (above).
10. **Home screen parts** on/off: clock, last shot, beans, Start/Cool
    buttons, status line (Setup or web page).
11. **Rocket** and **VBM** themes, plus **Machine**, which follows the
    Machine setting so each timer matches its machine. Themes are one table
    at the top of `ui.cpp`; a new row shows up everywhere.
12. **High contrast**: white and yellow on black, larger text in Setup.
13. **Undo** a deleted shot: tap the box within 5 seconds.
14. **Wipe lock**: hold Home for a second (or Setup > Lock to wipe) and touch
    is off for 30 s (Setup > Wipe lock).
15. **Idle screen**: after 5 min (Setup > Idle after) a big clock with the
    date and last shot, or the logo. A tap wakes it; the backlight still
    turns off at Sleep after.
16. **QR codes** on the Wi-Fi tab: one to join the hotspot, one to open the
    web page.

## How a shot is detected

Exactly as in the ESP32 build: 500 accelerometer samples a second, worked out
every 100 ms into "how much is the machine shaking" (largest per-axis standard
deviation, m/s^2) and "how much of that is at 50/100 Hz" (the vibe pump's own
rhythm).

## USB serial console

115200 baud. `help`, `status` (GY-521, light sensor, free memory, machine,
hotspot name and password, storage, MQTT), `vib on`,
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
* **Touch (cyd-r5)**: the touch chip is now read in software so the microSD
  card can use the SPI unit. Same readings as before, but if touch stops
  working after the update, that's the first suspect.
* **cyd-r7 screens**: the gauge, QR codes and walkthrough are drawn blind;
  sizes and positions may need nudging once seen on the panel. Sideways
  swipes depend on how cleanly the resistive panel tracks a drag.
* **microSD**: card detection and writing (FAT32 cards up to 32 GB).
* **Home Assistant**: discovery tested only against the MQTT discovery format,
  not a live Home Assistant.
* **Rollback**: relies on the bootloader's rollback support (it is switched
  on in the framework), never tried with a bad update.
