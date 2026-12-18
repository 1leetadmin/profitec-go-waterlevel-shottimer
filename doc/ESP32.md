# E61 shot timer, ESP32 edition

ESP32 DevKit + 1.8" TFT + KY-040 encoder + GY-521 vibration sensor.
Code: `esp32/` (own PlatformIO project). Wiring: `doc/ESP32_WIRING.md`.
Flashing: `doc/ESP32_FLASHING.md`.

**Status: everything below compiles and is built by CI, but none of it has run on
real hardware yet.** Expect to tune the threshold and maybe the panel type.

## The 20 additions

| # | Addition | Status |
|---|---|---|
| 1 | Shot history: last 50 shots kept through power-off, scroll with the knob | built |
| 2 | Daily stats: shots today, average time, consistency, average score | built |
| 3 | Recipe presets (Espresso, Ristretto, Lungo, Custom): target ring and colour zones follow the recipe | built |
| 4 | Live vibration graph during the shot (screen and web) | built |
| 5 | Shot quality score: 70 % time on target, 30 % pump steadiness | built, experimental |
| 6 | Flush vs shot: runs under 12 s are logged as flushes (group flush, HX cooling flush, autofill) | built |
| 7 | Auto-calibration wizard | built |
| 8 | 50 Hz pump fingerprint filter (off by default) | built, experimental |
| 9 | Warm-up timer: READY 25 min after power-on | built |
| 10 | Standby clock in NZ time and "last shot 2h ago" | built (needs Wi-Fi for the clock) |
| 11 | Backflush reminder every 50 shots | built |
| 12 | Descale (90 days) and gasket (365 days) reminders, lifetime counter | built (days need the clock) |
| 13 | Night dimming (21:00-06:00 at 15 %) and sleep after 10 min | built |
| 14 | Themes (Classic, Zones, Digits, Night, Mono), colour zones, rotation, Headshot Coffee boot logo | built |
| 15 | Wi-Fi setup hotspot "E61-Timer" | built |
| 16 | Web dashboard: live timer, history, stats, settings, recipes, service | built |
| 17 | Shot log download as CSV spreadsheet | built |
| 18 | Bean and grind log saved with each shot | built |
| 19 | Wireless firmware updates from the web page | built |
| 20 | Phone notifications through the free ntfy app | built, off until a topic is set |

Defaults chosen while waiting for answers (all changeable in the menu or on the web
page): sensor mounted on the machine body near the pump; timer powered on together
with the machine (the warm-up timer counts from power-on); 2.4 GHz Wi-Fi reaches
the machine; ESP32 board 30- or 38-pin (both work).

## Using the knob

**Pages** (turn to move between them, dots in the top right show where you are):

| Page | Push | Hold 1 s |
|---|---|---|
| Home: clock, warm-up, recipe, last shot, reminders | next recipe | settings menu |
| Stats | next theme | settings menu |
| History | scroll mode (turn = scroll, push = leave) | settings menu |
| Service | select mode (turn = pick) | in select mode: mark done |
| Wi-Fi | start the setup hotspot | settings menu |

During a shot the screen shows the timer; after the shot the result (time, score)
stays for 15 s. A push or a turn clears it.

**Settings menu** (hold 1 s): turn to pick a line, push to change it (turn to set,
push again to finish). Hold 1 s to save and leave. It also saves after 60 s without
touching the knob.

## Auto-calibrate (do this once after mounting the sensor)

1. Hold the knob 1 s, pick **Auto-calibrate**, push.
2. Keep hands off for 6 s while it measures the quiet machine.
3. Run the pump (flush the group) when asked, keep it running about 5 s.
4. It shows the numbers and a new threshold. Push to save, hold to cancel.

It also sets the minimum for the 50 Hz filter. Turn the filter on afterwards only if
bumps or tamping still start the timer.

## How a shot is detected

The GY-521 is read 500 times a second. Every 100 ms the firmware works out how much
the machine is shaking (standard deviation of acceleration, m/s², largest axis) and
how much of that shaking is at 50 Hz and 100 Hz, the vibe pump's own rhythm. The
timer starts when the shaking stays above the threshold for the start delay (2 s),
counted from the first vibration, and stops when it has been quiet for the stop
delay (1 s). The numbers are on a different scale from the old Waveshare board, so
use Auto-calibrate rather than the old threshold.

## Web page

Open the address shown at the bottom of the Home page, or http://e61timer.local.
Tabs: Live, History (with CSV download), Recipes, Settings, Service, System (Wi-Fi
and firmware update). If you set a web password, changes ask for user `admin` and
that password; viewing stays open on your home network.

## Phone notifications

1. Install **ntfy** (Android or iPhone, free).
2. Subscribe to a topic with a hard-to-guess name, for example `peter-e61-8q2v`.
   Anyone who knows the name can read it.
3. Enter the same name on the web page, Settings, Phone notifications. Save, then
   **Send test**.

You get "Machine ready" after the warm-up, "Shot done 28.4 s, score 82" after each
shot, and "Backflush due" when it's time.

## USB serial console

115200 baud. Type `help`. Useful: `status`, `vib on` (prints every reading),
`thresh 0.4`, `wifi <name> <password>`, `panel 1`, `rotation 1`, `factory`.
