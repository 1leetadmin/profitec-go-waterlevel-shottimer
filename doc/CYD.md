# E61 shot timer, CYD edition

Guition **ESP32-2432S028** "Cheap Yellow Display" (2.8" 320x240 touch screen,
ESP32, RGB LED, speaker socket, light sensor) + a vibration sensor on its CN1
plug: either a **GY-521** (MPU6050) or the **RP2040 sensor node** (your
Waveshare RP2040-LCD-1.28, using only its motion sensor).

* Code: `cyd/` (its own PlatformIO project, env `cyd`) and `cyd/sensor-node/`
  (env `node`, for the RP2040 board). The `esp32/` (ST7735) and RP2040 builds
  are untouched.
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
* **Two vibration sensors to choose from** (Setup > Sensor): Auto (GY-521 if
  one answers at power-on, otherwise the sensor node), GY-521, Sensor node.
  The timer restarts when you change it.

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

## How a shot is detected

Exactly as in the ESP32 build: 500 accelerometer samples a second, worked out
every 100 ms into "how much is the machine shaking" (largest per-axis standard
deviation, m/s^2) and "how much of that is at 50/100 Hz" (the vibe pump's own
rhythm). With the sensor node the RP2040 only reads the sensor and streams the
raw samples; the CYD does all the maths, so threshold, calibration and filter
behave the same for both sensors.

## USB serial console

115200 baud. `help`, `status` (sensor, node frame count, light sensor, free
memory), `vib on`, `thresh 0.4`, `panel 0-2`, `invert 0|1`, `rotation 0|1`,
`touchcal`, `sensor 0-2`, `beep`, `wifi <name> <password>`, `factory`.

## Untested

None of this has run on a real CYD or on the RP2040 sensor node yet. The parts
most likely to need a tweak:

* **Panel type and colours** on your two-USB board (ST7789 vs ILI9341,
  inversion, red/blue order). All switchable on the screen and the console.
* **Touch accuracy** before calibration (the defaults are the usual CYD
  numbers; calibration fixes any board).
* **Light sensor direction and range** (hence "On" and "On (rev)").
* **Speaker loudness** ("Quiet" uses a low duty cycle; depends on the speaker).
* **Sensor node**: the QMI8658 set-up and the UART link have not been tried on
  your board; the CYD shows "No vibration sensor (sensor node)" until frames
  arrive. The node's USB console prints a status line every 2 s.
* **Thresholds**: the sensor node's QMI8658 reads on the same scale as the
  MPU6050, but mounting differs, so run Auto-calibrate either way.
