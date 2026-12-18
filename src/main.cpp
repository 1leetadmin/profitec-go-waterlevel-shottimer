#include <Arduino.h>
#include <pico/rand.h>
#include <graphics.h>
#include <counter.h>
#include <serialutils.h>
#include <ringindicator.h>
#include <interpolator.h>
#include <Roboto_Light20pt7b.h>
#include <SoftwareSerial.h>
#include <QMI8658.h>
#include <display.h>
#include <levelsensor.h>
#include <statusindicator.h>
#include <greetingdisplay.h>
#include <config.h>
#include <settings.h>
#include <vibration.h>
#include <serialconsole.h>
#include <settingsmenu.h>

// UI elements
Counter counter;
Interpolator interpolator;
RingIndicator ring;
StatusIndicator status;
GreetingDisplay greeting;

// Initial ring indicator color
uint16_t currRingColor = RING_COLOR_OK;
// Fill level percentage tracker
float currPerc, targetPerc = 0;
// Sleep states
bool isAwake, isVibrating, isVibratingPrev = false;
// Timing
long tLastVibration = 0;
long tVibrationOnset = 0;
long loopStart, loopEnd = 0;

/**
 * Shows the timer value and its progress on the ring.
 */
void showTimer(long tPassed) {
  float timerSeconds = ((float)tPassed) / TIMER_INCREMENT_MS;
  if(timerSeconds > 255) timerSeconds = 255;
  float timerProgress = (timerSeconds / TARGET_TIME_SEC) * 100.0;
  if(timerProgress > 100.0) timerProgress = 100.0;
  // Ring turns green once the target time is reached
  uint16_t timerColor = (timerProgress >= 100.0) ? RING_COLOR_TIMER_COMPLETE : RING_COLOR_TIMER;
  counter.update(timerSeconds, COUNTER_COLOR);
  ring.updatePrec(timerProgress, timerColor);
}


/**
 * Called once a vibration has been detected while awake. Keeps sampling
 * until the vibration has lasted for the start debounce time.
 * Returns false if the vibration stops for longer than the stop delay first
 * (e.g. a bump from the portafilter), true if it should be timed as a shot.
 */
bool confirmShotStart(long tOnset) {
  while((long)(millis() - tOnset) < (long)Settings::current.startDebounceMs) {
    if(Vibration::check()) {
      tLastVibration = millis();
    } else if((long)(millis() - tLastVibration) > (long)Settings::current.stopDelayMs) {
      return false;
    }
  }
  return true;
}


/**
 * Routine that shows and increases a timer while the pump is vibrating.
 * Finishes once no vibration was detected for the configured stop delay.
 * Also shows timer progress on the ring indicator.
 */
void timerRoutine(long tStart) {
  // Hide greeting if shown
  greeting.hide();

  // Setup ring for timer mode - leave gap at bottom for "s" indicator
  ring.setLimits(0.2*PI, 1.8*PI);
  ring.setOffset(0);

  // Show timer UI
  status.showStatus(StatusIndicatorState::TIMER, STATUS_COLOR);
  long shownSecond = (millis() - tStart) / TIMER_INCREMENT_MS;
  showTimer(millis() - tStart);

  while(true) {
    if(Vibration::check()) {
      tLastVibration = millis();
    } else if((long)(millis() - tLastVibration) > (long)Settings::current.stopDelayMs) {
      break;
    }

    // Only redraw when the displayed second changes
    long tPassed = millis() - tStart;
    long second = tPassed / TIMER_INCREMENT_MS;
    if(second != shownSecond) {
      shownSecond = second;
      showTimer(tPassed);
    }
  }

  // Final shot time: up to the last detected vibration, so the stop delay
  // is not counted as part of the shot
  showTimer(tLastVibration - tStart);
}

/**
 * Routine that tries to read a valid filllevel. If a valid value
 * is read, the filllevel is displayed after an animation.
 * If water sensor is disabled, show greeting message instead.
 */
void levelRoutine(float transitionTime) {
  // Only try to read sensor if it's enabled
  if(ENABLE_WATER_SENSOR) {
    // Reset ring limits for water level display (make space for status at bottom)
    ring.setLimits(0.2*PI, 1.8*PI);
    // Reset offset to 0 for water level display (no rotation)
    ring.setOffset(0);
    
    // Try to get fill level
    targetPerc = LevelSensor::getFillPercentage();
    
    // Choose ring color based on percentage
    if(targetPerc > LEVEL_BAD_PERC) {
      currRingColor = RING_COLOR_OK;
    } else {
      currRingColor = RING_COLOR_BAD;
    }

    if(targetPerc > -1) {
      // Valid sensor reading
      status.showStatus(StatusIndicatorState::LEVEL, STATUS_COLOR);
      counter.update(currPerc, COUNTER_COLOR);
      ring.updatePrec(currPerc, currRingColor);
      greeting.hide();
    } else {
      // Sensor error - show error state
      status.showStatus(StatusIndicatorState::ERROR, STATUS_COLOR);
      counter.hide();
      ring.updatePrec(100, currRingColor);
      greeting.hide();
    }

    // Gradually wakeup display
    for(int i=0; i < 100; i++) {
      Display::setBrightness(i);
      sleep_ms(DIM_STEP_DELAY_MS);
    }

    if(targetPerc > -1) {
      // Transition
      interpolator.setFromTo(currPerc, targetPerc, transitionTime);
      while(!interpolator.next(currPerc)) {
          loopStart = millis();
          ring.updatePrec(currPerc, currRingColor);
          counter.update(currPerc, COUNTER_COLOR);
          loopEnd = millis();
          if(loopEnd-loopStart < FRAME_TIME_MS) {
              sleep_ms(FRAME_TIME_MS - (loopEnd-loopStart));
          }
      }
    }
  } else {
    status.hide();
    counter.hide();
    ring.hide();  // Hide ring completely when no sensor
    greeting.showRandom(COUNTER_COLOR);
    
    // Gradually wakeup display
    for(int i=0; i < 100; i++) {
      Display::setBrightness(i);
      sleep_ms(DIM_STEP_DELAY_MS);
    }
  }
}

/**
 * Wakes up the system by triggering the level routine and resetting the current fill percentage.
 */
void systemWake() {
  // Reset level
  currPerc = 0;
  isAwake = true;
  levelRoutine(TRANSITION_TIME_LONG_MS);
  
}


/**
 * Puts the system to sleep state by dimming the display and hiding UI elements
 * Note: The MCU is not actually put to sleep, just the display is turned off.
 */
void systemSleep() {
  // Gradually dim display
  for(int i=99; i > -1; i--) {
    Display::setBrightness(i);
    sleep_ms(DIM_STEP_DELAY_MS);
  }

  // Hide UI elements
  counter.hide();
  status.hide();
  ring.hide();
  greeting.hide();

  // Wipe display
  Display::clear(BLACK);

  isAwake = false;
}


/**
 * Handles a press of the BOOT button. Holding it for SETTINGS_HOLD_MS opens
 * the settings menu, a shorter press just wakes the display.
 */
void handleButton() {
  unsigned long t0 = millis();
  while(SettingsMenu::buttonPressed() && millis() - t0 < SETTINGS_HOLD_MS) {
    sleep_ms(10);
  }

  if(millis() - t0 < SETTINGS_HOLD_MS) {
    // Short press
    tLastVibration = millis();
    if(!isAwake) systemWake();
    return;
  }

  // Long hold: open settings menu
  counter.hide();
  status.hide();
  ring.hide();
  greeting.hide();
  Display::clear(BLACK);
  Display::setBrightness(99);
  // Wait for release so the hold is not taken as the first menu press
  while(SettingsMenu::buttonPressed()) sleep_ms(10);

  SettingsMenu::run();

  // Back to the normal screen
  isAwake = false;
  isVibratingPrev = false;
  tLastVibration = millis();
  systemWake();
}


void setup() {

    Serial.begin(9600);

    // Load shot detection settings from flash (defaults from config.h if none)
    Settings::load();

    // Initialize display
    Display::init();
    Display::clear(BLACK);

    // Initialize IMU
    QMI8658_init();

    // Initialize level sensor only if enabled
    if(ENABLE_WATER_SENSOR) {
      LevelSensor::init();
      // Update ring limits to make space for status symbol at the bottom
      ring.setLimits(0.2*PI, 1.8*PI);
    }

    systemWake();

}

void loop() {

    SerialConsole::poll();

    if(SettingsMenu::buttonPressed()) {
      handleButton();
      return;
    }

    isVibrating = Vibration::check();
    if(isVibrating) {
      if(!isVibratingPrev) tVibrationOnset = millis();
      tLastVibration = millis();
    }

    if(!isAwake && isVibrating) {
      // System is sleeping and vibrating
      systemWake();
    } else if(isVibrating) {
      // System is awake and vibrating: start the timer once the vibration
      // has lasted for the start debounce time
      if(ENABLE_TIMER && confirmShotStart(tVibrationOnset)) {
        timerRoutine(tVibrationOnset);
        // Vibration stopped, go back to show fill level
        levelRoutine(TRANSITION_TIME_SHORT_MS);
      }
      // Either the shot is over or it was just a bump: the next vibration
      // starts a new onset
      isVibrating = false;
    } else if(isAwake && ((millis() - tLastVibration) > SLEEP_TIMEOUT_MS)) {
      // Sleep due to timeout
      systemSleep();
    }

    isVibratingPrev = isVibrating;
}
