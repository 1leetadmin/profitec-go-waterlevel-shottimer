#ifndef _CONFIG_H
#define _CONFIG_H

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
// Target shot time in seconds. The progress ring will fill from 0 to 100%
// as the timer approaches this value
#define TARGET_TIME_SEC 27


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
// Color of ring-indicator when showing timer progress (before reaching target)
#define RING_COLOR_TIMER MAGENTA
// Color of ring-indicator when timer reaches 100% (target time reached)
#define RING_COLOR_TIMER_COMPLETE GREEN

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
// Rotation of display
// Depending on the side at which the sensor is mounted, a different rotation
// value is required:
// Right:       90
// Left:        270
// Top:         0
// Bottom:      180
#define ROTATION 270
// Time after which the display goes dark when no vibration was detected
#define SLEEP_TIMEOUT_MS 60000
// Delay between dimming steps. Dimming is performed from 100 to 0 in decrements of 1.
#define DIM_STEP_DELAY_MS 1



#endif