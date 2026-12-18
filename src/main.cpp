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
#include <logo.h>
#include <config.h>
#include <settings.h>
#include <vibration.h>
#include <serialconsole.h>
#include <settingsmenu.h>
#include <themes.h>
#include <textlabel.h>
#include <orientation.h>
#include <buttons.h>
#include <encoder.h>

// UI elements
Counter counter;
Interpolator interpolator;
RingIndicator ring;
StatusIndicator status;
GreetingDisplay greeting;
TextLabel themeLabel(120, 72);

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
// Zone tick marks currently on screen
bool ticksShown = false;
// Theme preview after a short BOOT press
bool previewActive = false;
unsigned long tPreviewEnd = 0;
// Theme changed with the encoder but not saved to flash yet (saved once
// the turning stops, not on every click)
bool themeUnsaved = false;

/**
 * Saves a theme picked with the encoder.
 */
void saveThemeIfChanged() {
  if(!themeUnsaved) return;
  themeUnsaved = false;
  Settings::save();
}

// Ring range used while timing (gap at the bottom for the "s")
const float TIMER_RAD_MIN = 0.2*PI;
const float TIMER_RAD_MAX = 1.8*PI;
// Zone tick marks sit just outside the ring
const uint8_t TICK_RADIUS = RING_RADIUS + 14;
const uint8_t TICK_DOT_RADIUS = 3;

/**
 * Draws (or erases, with erase=true) the dots outside the ring that mark
 * where the orange and red zones start and where the ring is full.
 */
void drawZoneTicks(bool erase) {
  const Theme& theme = Themes::active();
  const uint8_t marks[] = { Settings::current.greenEndSec,
                            Settings::current.orangeEndSec,
                            Settings::current.targetSec };
  for(uint8_t i = 0; i < 3; i++) {
    float frac = (float)marks[i] / Settings::current.targetSec;
    if(frac > 1.0f) frac = 1.0f;
    float rad = TIMER_RAD_MIN + frac * (TIMER_RAD_MAX - TIMER_RAD_MIN);
    uint8_t x = RING_CENTER_X + sinf(rad) * TICK_RADIUS;
    uint8_t y = RING_CENTER_Y + cosf(rad) * TICK_RADIUS;
    uint16_t color = erase ? BLACK : theme.zoneColor[i < 2 ? i + 1 : 2];
    Graphics::drawFullCircle(x, y, TICK_DOT_RADIUS + (erase ? 1 : 0), color);
  }
  ticksShown = !erase;
}

/**
 * Removes everything from the screen.
 */
void hideAll() {
  if(ticksShown) drawZoneTicks(true);
  themeLabel.hide();
  counter.hide();
  status.hide();
  ring.hide();
  greeting.hide();
  previewActive = false;
}

/**
 * Fades the backlight up to the active theme's brightness.
 */
void fadeIn() {
  uint8_t target = Themes::active().brightness;
  for(int i = 0; i <= target; i++) {
    Display::setBrightness(i);
    sleep_ms(DIM_STEP_DELAY_MS);
  }
}

/**
 * Prepares the ring for timer mode with the active theme.
 */
void setupTimerRing() {
  const Theme& theme = Themes::active();
  ring.setLimits(TIMER_RAD_MIN, TIMER_RAD_MAX);
  ring.setOffset(0);
  ring.setWidth(theme.ringWidth);
  if(theme.showTicks) drawZoneTicks(false);
}

/**
 * Shows the timer value and its progress on the ring.
 */
void showSeconds(float timerSeconds) {
  if(timerSeconds < 0) timerSeconds = 0;
  if(timerSeconds > 255) timerSeconds = 255;
  const Theme& theme = Themes::active();
  // Colour follows the whole second shown, so it changes together with the
  // number: green 0-19, orange 20-24, red from 25 (with default limits)
  uint8_t second = (uint8_t)timerSeconds;
  uint16_t zoneColor = theme.zoneColor[Themes::zoneFor(second)];
  float timerProgress = (timerSeconds / Settings::current.targetSec) * 100.0;
  if(timerProgress > 100.0) timerProgress = 100.0;
  counter.update(second, theme.colorDigits ? zoneColor : theme.digitColor);
  if(theme.showRing) ring.updatePrec(timerProgress, zoneColor);
}

void showTimer(long tPassed) {
  showSeconds(((float)tPassed) / TIMER_INCREMENT_MS);
}


/**
 * Shot alert: from Settings::current.alertSec on, the whole screen flashes
 * (colours inverted on and off) at full brightness so the time is easy to
 * catch from across the bar.
 */
struct ShotAlert {
  bool active = false;
  bool inverted = false;
  unsigned long tStart = 0;
  unsigned long tToggle = 0;

  void update(long second) {
    uint8_t at = Settings::current.alertSec;
    if(at == 0) return;
    unsigned long now = millis();
    if(!active) {
      if(second < at) return;
      active = true;
      tStart = now;
      tToggle = now;
      Display::setBrightness(100);
      setInverted(true);
      return;
    }
    if(ALERT_FLASH_MS > 0 && now - tStart >= (unsigned long)ALERT_FLASH_MS) {
      if(inverted) setInverted(false);
      return;
    }
    if(now - tToggle >= ALERT_FLASH_INTERVAL_MS) {
      tToggle = now;
      setInverted(!inverted);
    }
  }

  // Back to the normal look (call when the shot ends)
  void end() {
    if(inverted) setInverted(false);
    if(active) Display::setBrightness(Themes::active().brightness);
    active = false;
  }

  void setInverted(bool on) {
    inverted = on;
    Display::setInverted(on);
  }
};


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
  // Clear the idle screen / theme preview
  hideAll();

  // Setup ring (and zone marks) for timer mode - gap at bottom for "s"
  setupTimerRing();

  // Show timer UI
  status.showStatus(StatusIndicatorState::TIMER, STATUS_COLOR);
  long shownSecond = (millis() - tStart) / TIMER_INCREMENT_MS;
  showTimer(millis() - tStart);
  ShotAlert alert;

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
    alert.update(second);
  }
  alert.end();

  // Final shot time: up to the last detected vibration, so the stop delay
  // is not counted as part of the shot
  showTimer(tLastVibration - tStart);

  // Keep the final time on screen for a while. A button press or a new
  // shot ends the hold early.
  unsigned long tHold = millis();
  while(millis() - tHold < SHOT_RESULT_HOLD_MS) {
    SerialConsole::poll();
    if(SettingsMenu::buttonPressed() || SettingsMenu::takeLatchedPress() || Buttons::bPressed()
       || Encoder::pushed() || Encoder::takeSteps() != 0) {
      // Dismiss: swallow this press so it does not also switch the theme
      Buttons::waitRelease();
      Encoder::clearSteps();
      break;
    }
    if(Vibration::check()) break;
    sleep_ms(20);
  }
  if(ticksShown) drawZoneTicks(true);
}

/**
 * Shows the active theme's name with a sample shot (orange zone) so the
 * look can be judged. The idle screen comes back after THEME_PREVIEW_MS.
 */
void showThemePreview() {
  hideAll();
  const Theme& theme = Themes::active();
  Display::setBrightness(theme.brightness);
  setupTimerRing();
  status.showStatus(StatusIndicatorState::TIMER, STATUS_COLOR);
  // Sample time halfway through the orange zone
  float sample = (Settings::current.greenEndSec + Settings::current.orangeEndSec) / 2.0f;
  showSeconds(sample);
  themeLabel.show(theme.name, theme.digitColor);
  previewActive = true;
  tPreviewEnd = millis() + THEME_PREVIEW_MS;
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
    if(ticksShown) drawZoneTicks(true);
    themeLabel.hide();
    ring.setLimits(0.2*PI, 1.8*PI);
    ring.setWidth(RING_WIDTH);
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
    fadeIn();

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
    hideAll();  // Hide ring completely when no sensor
    greeting.showRandom(Themes::active().digitColor);
    
    // Gradually wakeup display
    fadeIn();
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
  for(int i=Themes::active().brightness; i > -1; i--) {
    Display::setBrightness(i);
    sleep_ms(DIM_STEP_DELAY_MS);
  }

  // Hide UI elements
  hideAll();

  // Wipe display
  Display::clear(BLACK);

  isAwake = false;
}


void openSettingsMenu();

/**
 * Handles a press of the BOOT button (or external button A). Holding it for SETTINGS_HOLD_MS opens
 * the settings menu, a shorter press just wakes the display.
 */
void handleButton() {
  unsigned long t0 = millis();
  while(SettingsMenu::buttonPressed() && millis() - t0 < SETTINGS_HOLD_MS) {
    sleep_ms(10);
  }

  if(millis() - t0 < SETTINGS_HOLD_MS) {
    // Short press: wakes the screen, or switches to the next theme if the
    // screen is already on
    tLastVibration = millis();
    if(!isAwake) {
      systemWake();
    } else {
      Settings::current.theme = (Settings::current.theme + 1) % Themes::COUNT;
      Settings::save();
      showThemePreview();
    }
    // Wait for release so one press is one step
    while(SettingsMenu::buttonPressed()) sleep_ms(10);
    return;
  }

  openSettingsMenu();
}


/**
 * Opens the settings menu and returns to the normal screen afterwards.
 */
void openSettingsMenu() {
  saveThemeIfChanged();
  hideAll();
  Display::clear(BLACK);
  Display::setBrightness(99);
  // Wait for release so the hold is not taken as the first menu press
  Buttons::waitRelease();

  SettingsMenu::run();
  Display::setBrightness(Themes::active().brightness);

  // Back to the normal screen
  isAwake = false;
  isVibratingPrev = false;
  tLastVibration = millis();
  systemWake();
}


/**
 * Encoder push outside the menu: a short push wakes the screen (and keeps
 * it on), holding it for ENC_LONG_PRESS_MS opens the settings menu.
 */
void handleEncoderPush() {
  unsigned long t0 = millis();
  while(Encoder::pushed() && millis() - t0 < ENC_LONG_PRESS_MS) {
    sleep_ms(10);
  }
  tLastVibration = millis();
  if(millis() - t0 >= ENC_LONG_PRESS_MS) {
    openSettingsMenu();
  } else if(!isAwake) {
    systemWake();
  }
  Encoder::waitRelease();
  Encoder::clearSteps();
}

/**
 * Encoder turn outside the menu: the first click wakes a dark screen,
 * after that each click shows the next (clockwise) or previous theme.
 */
void handleEncoderTurn(int steps) {
  tLastVibration = millis();
  if(!isAwake) {
    systemWake();
    Encoder::clearSteps();  // turns during the wake animation don't count
    return;
  }
  int n = Themes::COUNT;
  Settings::current.theme = (uint8_t)((((int)Settings::current.theme + steps) % n + n) % n);
  themeUnsaved = true;
  showThemePreview();
}

/**
 * Redraws the screen after the display rotation changed.
 */
void redrawAfterRotation() {
  hideAll();
  Display::clear(BLACK);
  if(isAwake) {
    levelRoutine(TRANSITION_TIME_SHORT_MS);
  }
}


/**
 * Shows the logo (include/logo.h) for SPLASH_MS at power-up, the right way
 * up for the saved rotation. A button press or encoder push skips it.
 * Serial "splash off" turns it off.
 */
void showSplash() {
  if(!Settings::splashEnabled()) return;
  Display::drawGray4(LOGO_4BPP, LOGO_COLOR);
  Display::setBrightness(Themes::active().brightness);
  unsigned long t0 = millis();
  while(millis() - t0 < SPLASH_MS) {
    if(SettingsMenu::buttonPressed() || Buttons::bPressed()) {
      Buttons::waitRelease();
      break;
    }
    if(Encoder::pushed()) {
      Encoder::waitRelease();
      break;
    }
    sleep_ms(10);
  }
  SettingsMenu::takeLatchedPress();
  Encoder::clearSteps();
  Display::clear(BLACK);
}

/**
 * Shows the firmware build and the active rotation for a few seconds at
 * power-up, so it is easy to confirm which build is running. Pressing
 * BOOT (or button A/B) meanwhile shows "button OK" to confirm the button
 * is detected; turning the encoder shows "turn right"/"turn left" and
 * pushing it shows "push OK".
 */
void showBootLabel() {
  char buf[24];
  TextLabel line1(120, 90);
  TextLabel line2(120, 135);
  TextLabel line3(120, 180);
  snprintf(buf, sizeof(buf), "fw %s", FW_VERSION);
  line1.show(buf, WHITE);
  const DisplaySettings& d = Settings::display;
  if(d.autoMode) snprintf(buf, sizeof(buf), "rot auto %c", d.autoMode == 1 ? 'A' : 'B');
  else snprintf(buf, sizeof(buf), "rot %u", Display::getRotation());
  line2.show(buf, CYAN);
  Display::setBrightness(Themes::active().brightness);
  Serial.printf("firmware %s, rotation %u%s\r\n", FW_VERSION, Display::getRotation(),
                d.autoMode ? " (auto)" : "");

  bool buttonSeen = false;
  unsigned long t0 = millis();
  while(millis() - t0 < BOOT_LABEL_MS) {
    if(!buttonSeen && (SettingsMenu::buttonPressed() || Buttons::bPressed())) {
      buttonSeen = true;
      line3.show("button OK", GREEN);
      t0 = millis();  // keep it up a little longer
      Buttons::waitRelease();
    }
    // Encoder check: shows which way a turn was read, and the push switch
    if(Encoder::pushed()) {
      line3.show("push OK", GREEN);
      t0 = millis();
      Encoder::waitRelease();
    }
    int steps = Encoder::takeSteps();
    if(steps != 0) {
      line3.show(steps > 0 ? "turn right" : "turn left", GREEN);
      t0 = millis();
    }
    sleep_ms(10);
  }
  SettingsMenu::takeLatchedPress();
  Encoder::clearSteps();
  line1.hide();
  line2.hide();
  line3.hide();
}


void setup() {

    Serial.begin(9600);

    // BOOT plus optional external buttons
    Buttons::init();
    // Optional rotary encoder
    Encoder::init();

    // Load shot detection settings from flash (defaults from config.h if none)
    Settings::load();

    // Initialize display
    Display::init();
    Display::clear(BLACK);

    // Initialize IMU
    QMI8658_init();

    // Display rotation (manual, or auto from gravity)
    Orientation::begin();

    showSplash();
    showBootLabel();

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

    if(SettingsMenu::buttonPressed() || SettingsMenu::takeLatchedPress()) {
      handleButton();
      SettingsMenu::takeLatchedPress();  // a press is handled once
      return;
    }

    // External button B: straight into the settings menu
    if(Buttons::bPressed()) {
      tLastVibration = millis();
      openSettingsMenu();
      return;
    }

    // Rotary encoder: push = wake / hold for the menu, turn = theme
    if(Encoder::pushed()) {
      handleEncoderPush();
      return;
    }
    int encSteps = Encoder::takeSteps();
    if(encSteps != 0) {
      handleEncoderTurn(encSteps);
      return;
    }

    // Theme preview over: back to the idle screen
    if(previewActive && (long)(millis() - tPreviewEnd) > 0) {
      saveThemeIfChanged();
      hideAll();
      levelRoutine(TRANSITION_TIME_SHORT_MS);
    }

    isVibrating = Vibration::check();
    if(isVibrating) {
      if(!isVibratingPrev) tVibrationOnset = millis();
      tLastVibration = millis();
    }

    // Auto-orient: only fed while nothing is happening. The shot timer
    // runs in its own loop (timerRoutine), so the screen can't turn mid-shot.
    bool idle = !isVibrating && (millis() - tLastVibration) > ORIENT_IDLE_MS;
    if(Orientation::update(idle)) {
      redrawAfterRotation();
      return;
    }

    if(!isAwake && isVibrating) {
      // System is sleeping and vibrating
      systemWake();
    } else if(isVibrating) {
      // System is awake and vibrating: start the timer once the vibration
      // has lasted for the start debounce time
      if(ENABLE_TIMER && confirmShotStart(tVibrationOnset)) {
        saveThemeIfChanged();
        timerRoutine(tVibrationOnset);
        // Vibration stopped, go back to show fill level
        levelRoutine(TRANSITION_TIME_SHORT_MS);
        // Presses during the shot were handled there (or ignored)
        SettingsMenu::takeLatchedPress();
        Encoder::clearSteps();
      }
      // Either the shot is over or it was just a bump: the next vibration
      // starts a new onset
      isVibrating = false;
    } else if(isAwake && ((millis() - tLastVibration) > SLEEP_TIMEOUT_MS)) {
      // Sleep due to timeout
      saveThemeIfChanged();
      systemSleep();
    }

    isVibratingPrev = isVibrating;
}
