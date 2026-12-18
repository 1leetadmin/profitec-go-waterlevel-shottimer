#ifndef _CONFIG_H
#define _CONFIG_H

// Build label shown on screen at power-up (CI sets it to r<run number>,
// which matches the GitHub release name firmware-<run number>)
#ifndef FW_VERSION
#define FW_VERSION "local"
#endif
// How long the build label is shown at power-up (ms)
#define BOOT_LABEL_MS 3000
// Logo splash shown first at power-up (ms). The picture is include/logo.h,
// made with tools/make_logo.py. Serial "splash off" turns it off.
#define SPLASH_MS 3000
// Colour of the logo's bright parts (the dark parts stay black)
#define LOGO_COLOR WHITE

// *******************************
//    Waterlevel sensor settings
// *******************************
// Set to true if you have a water level sensor installed, false if not
// When false, the system will display coffee-related greeting messages instead
#define ENABLE_WATER_SENSOR false
// Profitec Go water reservoir is ~25cm deep
// The intake for the pump sticks out about 2cm
// The sensor sticks around ~2cm into the tank
// So at 25cm - 2cm - 2cm = 21cm = 210mm, the pump starts sucking air (0% fill level)
#define LEVEL_MAX_DIST_MM 210
// DF-A02YYUW sensor has a blind distance of 3cm = 30mm
#define LEVEL_MIN_DIST_MM 30
// Number of times to try reading a value from the sensor
#define LEVEL_N_RETRY 10
// Delay between two consecutive read attempts
#define LEVEL_READ_DELAY_MS 10
// Percentage value below which the ring changes color from OK to BAD
#define LEVEL_BAD_PERC 25

// *******************************
//       IMU sensor settings
// *******************************
// Number of samples to read from IMU
#define IMU_N_SAMPLES 10
// Delay between two consecutive reads
#define IMU_READ_DELAY_MS 10

// *******************************
//  Shot detection defaults
// *******************************
// These are only the defaults. All three can be changed on the device
// (hold BOOT for 2s) or over USB serial (type "help") and are saved to flash.
//
// Minimum standard deviation of acceleration (m/s^2) on any axis that counts
// as "pump is running". Vibratory pumps (ULKA/CEME) on E61 machines such as
// the Rocket Appartamento or VBM Domobar typically read well above this while
// pumping and well below it at idle. Raise it if the timer starts from the
// boiler autofill or from bumps; lower it if a shot is not detected.
// Rotary pumps vibrate far less: expect to set it much lower there (often
// 0.03-0.15). The "Threshold" page in the settings menu shows the live
// level ("now") so it can be set with the pump running; the lowest
// setting is 0.02.
#define DEFAULT_VIB_THRESH 0.5
// How long the vibration has to last before the timer starts (ms).
// Filters out short bumps such as locking in or removing the portafilter.
// The shot time is still counted from the first detected vibration.
#define DEFAULT_START_DEBOUNCE_MS 2000
// How long the vibration has to be gone before the shot is over (ms).
// Bridges short dips in the measured vibration. The final time shown is
// the time of the last detected vibration, so this does not add to the shot.
#define DEFAULT_STOP_DELAY_MS 1000

// *******************************
//     Settings menu (BOOT button)
// *******************************
// Hold BOOT this long to open the settings menu
#define SETTINGS_HOLD_MS 2000
// Inside the menu: a press at least this long goes to the next setting
#define SETTINGS_LONG_PRESS_MS 700
// Menu closes without saving after this long without a button press
#define SETTINGS_MENU_TIMEOUT_MS 30000
// How often the live vibration level on the Threshold page is redrawn (ms)
#define THRESH_LIVE_INTERVAL_MS 400
// Threshold page: the live level pauses this long after any button press
// or encoder turn, so nothing else runs while the value is being changed
#define THRESH_LIVE_PAUSE_MS 3000
// Inside the menu: a hold this long saves and exits from any page
#define SETTINGS_SAVE_HOLD_MS 2500

// *******************************
//   External buttons (optional)
// *******************************
// Panel buttons wired from a free GPIO to GND (internal pull-up, no
// resistor needed). See doc/BUTTONS.md for wiring. BOOT keeps working.
// Set a pin to -1 if that button is not fitted.
//
// Button A = same as BOOT: tap = wake / next theme, hold 2s = settings menu;
//            in the menu tap = change value, hold = next setting.
// Button B = menu button: tap = open settings menu; in the menu
//            tap = next setting (saves after the last one).
//
// GP22 and GP21 are free on the RP2040-LCD-1.28 and sit on header H2
// (pins 14 and 12, Waveshare numbering), three rows from the GND pins
// (H2 pins 19 and 20).
#define EXT_BUTTON_A_PIN 22
#define EXT_BUTTON_B_PIN 21
// true: button pulls the pin to GND (normal push button or reed switch).
// false: module drives the pin HIGH when active (e.g. a TTP223 touch pad
// powered from 3.3V); the pin then gets a pull-down instead.
#define EXT_BUTTON_ACTIVE_LOW true
// Quiet time before a new press counts (filters contact bounce)
#define EXT_BUTTON_DEBOUNCE_MS 30
// How long the input must stay released before the press is over
#define EXT_BUTTON_RELEASE_MS 40

// *******************************
//   Rotary encoder (optional)
// *******************************
// EC11-style rotary encoder with push switch, or a KY-040 module.
// See doc/BUTTONS.md for wiring. BOOT and buttons A/B keep working.
// All pins sit in the same row of header H2 as GND and buttons A/B:
//   ENC_A_PIN   GP20 = H2 pin 10  (KY-040: CLK)
//   ENC_B_PIN   GP19 = H2 pin 8   (KY-040: DT)
//   ENC_SW_PIN  GP18 = H2 pin 6   (KY-040: SW)
//   ENC_POWER_PIN GP17 = H2 pin 4 (KY-040: +). Driven HIGH (3.3 V) to feed
//   the module's own pull-up resistors. A bare encoder doesn't use it.
// Common pin of the encoder and the switch's other leg go to GND.
// Set a pin to -1 to disable it.
//
// Outside the menu: turn = next/previous theme (wakes the screen first),
//                   push = wake / dismiss shot time,
//                   hold push ENC_LONG_PRESS_MS = open settings menu.
// In the menu:      turn = change value, push = next setting (saves
//                   after the last), hold push = save and exit.
#define ENC_A_PIN 20
#define ENC_B_PIN 19
#define ENC_SW_PIN 18
#define ENC_POWER_PIN 17
// Quarter steps per click. Most EC11/KY-040 encoders: 4. If one click
// changes the value twice, use 2; if it takes two clicks, use 4 again
// and check the wiring.
#define ENC_STEPS_PER_DETENT 4
// Turning the wrong way round? Set to true (or swap the A and B wires)
#define ENC_REVERSE false
// Hold the push switch this long to open the menu / save and exit (ms)
#define ENC_LONG_PRESS_MS 1000

// *******************************
//         Timer settings
// *******************************
// If you don't need the timer, you can disable it.
#define ENABLE_TIMER true
// How much milliseconds one increment of the counter needs
// For a precise shot time measurement, 1000ms should be used for a full second
// My Profitec GO seems to count a bit faster than 1000ms
#define TIMER_INCREMENT_MS 975
// The start debounce and stop delay are configured under
// "Shot detection defaults" above.
// Shot colour zones (defaults; change on the device or over serial).
// Green from 0s until DEFAULT_GREEN_END_SEC, orange until
// DEFAULT_ORANGE_END_SEC, red after that. The ring is full at
// DEFAULT_TARGET_SEC.
#define DEFAULT_GREEN_END_SEC 20
#define DEFAULT_ORANGE_END_SEC 25
#define DEFAULT_TARGET_SEC 30
// Theme shown after a fresh flash (0 = Classic, see src/themes.cpp)
#define DEFAULT_THEME 0
// How long the theme name is shown after switching themes (ms)
#define THEME_PREVIEW_MS 2500
// Shot alert: from this second on the screen flashes (black/white) so the
// time is easy to catch from across the bar. 0 = off. Change it on the
// device ("Alert at" page) or over serial ("alert 25"). Saved to flash.
#define DEFAULT_ALERT_SEC 25
// How fast the screen flashes during the alert (ms per half blink)
#define ALERT_FLASH_INTERVAL_MS 250
// How long the flashing lasts (ms). 0 = until the shot ends.
#define ALERT_FLASH_MS 0
// How long the final shot time stays on screen after the pump stops (ms).
// A BOOT press or the next shot clears it earlier.
#define SHOT_RESULT_HOLD_MS 15000


// *******************************
//         Counter settings
// *******************************
// Center point position of counter in pixels
#define COUNTER_CENTER_X 120
#define COUNTER_CENTER_Y 120
// Color of counter
#define COUNTER_COLOR WHITE

// *******************************
//     RingIndicator settings
// *******************************
// Center point position of ring-indicator in pixels
#define RING_CENTER_X 120
#define RING_CENTER_Y 120
// Radius of ring-indicator in pixels
#define RING_RADIUS 100
// Width of ring-indicator in pixels
#define RING_WIDTH 15
// Color of ring-indicator if fill level percentage > LEVEL_BAD_PERC
#define RING_COLOR_OK CYAN
// Color of ring-indicator if fill level percentage <= LEVEL_BAD_PERC
#define RING_COLOR_BAD BRRED
// Timer colours come from the active theme (src/themes.cpp)

// *******************************
//    StatusIndicator settings
// *******************************
// Center point position of status-indicator in pixels
#define STATUS_CENTER_X 120
#define STATUS_CENTER_Y 215
// Color of status-indicator
#define STATUS_COLOR WHITE

// *******************************
//       Animation settings
// *******************************
// Target frame time for ring animation in milliseconds
#define FRAME_TIME_MS 20
// Animation time for ring-indicator when system wakes up
#define TRANSITION_TIME_LONG_MS 3000
// Animation time for ring-indicator after timer ends
#define TRANSITION_TIME_SHORT_MS 1500

// *******************************
//        Display settings
// *******************************
// Default rotation of display (used until another one is saved on the device).
// It can be changed on the device: hold BOOT 2s, then long-press to the
// "Rotation" page (0, 90, 180, 270, Auto A, Auto B). Saved to flash.
// Upstream mounting guide:
// Right:       90
// Left:        270
// Top:         0
// Bottom:      180
#define ROTATION 270

// Auto-orient (only used when "Auto A" / "Auto B" is chosen in the menu)
// Main loop only looks at gravity after the pump has been quiet this long (ms)
#define ORIENT_IDLE_MS 5000
// A sample only counts if its vibration level is below this fraction of the
// shot threshold
#define ORIENT_QUIET_FRACTION 0.5f
// Low-pass filter weight per sample (one sample about every 100 ms)
#define ORIENT_FILTER_ALPHA 0.08f
// Samples needed before the filter is trusted
#define ORIENT_MIN_SAMPLES 30
// A new rotation must hold this long before the screen turns (ms)
#define ORIENT_STABLE_MS 3000
// Hysteresis: a new quarter turn is only taken when the gravity angle is
// within this many degrees of its centre (45 = no hysteresis)
#define ORIENT_CAPTURE_DEG 30.0f
// Gravity component in the display plane needed to tell up from down (m/s^2).
// Below this the board is lying nearly flat and the rotation is kept.
#define ORIENT_MIN_INPLANE 5.0f
// Time after which the display goes dark when no vibration was detected
#define SLEEP_TIMEOUT_MS 60000
// Delay between dimming steps. Dimming is performed from 100 to 0 in decrements of 1.
#define DIM_STEP_DELAY_MS 1



#endif