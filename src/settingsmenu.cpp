#include <settingsmenu.h>
#include <buttons.h>
#include <encoder.h>
#include <settings.h>
#include <vibration.h>
#include <serialconsole.h>
#include <textlabel.h>
#include <display.h>
#include <graphics.h>
#include <orientation.h>
#include <config.h>
#include <themes.h>
#include <Arduino.h>
#include <stdio.h>

namespace {
    // Presets the tap cycles through. Serial allows any value in range.
    // Low steps are for rotary pumps, high ones for vibratory pumps.
    const float THRESH_STEPS[] = {0.02f, 0.03f, 0.04f, 0.05f, 0.06f, 0.08f,
                                  0.10f, 0.12f, 0.15f, 0.20f, 0.25f, 0.30f, 0.40f, 0.50f,
                                  0.60f, 0.75f, 1.00f, 1.25f, 1.50f, 2.00f, 3.00f};
    const uint16_t START_STEPS[] = {0, 500, 1000, 1500, 2000, 2500, 3000, 4000, 5000};
    const uint16_t STOP_STEPS[] = {250, 500, 750, 1000, 1500, 2000, 3000, 4000, 5000};

    // Zone limits step by one second inside these windows and wrap around
    const uint8_t GREEN_MIN = 10, GREEN_MAX = 30;
    const uint8_t ORANGE_MIN = 15, ORANGE_MAX = 35;
    const uint8_t TARGET_MIN = 20, TARGET_MAX = 45;

    // Shot alert: Off, then ALERT_MIN_SEC..ALERT_MAX_SEC in one second steps.
    // Below the lowest second comes Off; button taps wrap Off <-> max.
    uint8_t stepAlert(uint8_t v, int dir, bool wrap) {
        const uint8_t lo = Settings::ALERT_MIN_SEC, hi = Settings::ALERT_MAX_SEC;
        if(dir > 0) {
            if(v == 0) return lo;
            if(v >= hi) return wrap ? 0 : hi;
            return v + 1;
        }
        if(v == 0) return wrap ? hi : 0;
        if(v <= lo) return 0;
        return v - 1;
    }

    // One second up (dir > 0) or down. wrap: past the end goes round to the
    // other end (button taps); otherwise it stops at the end (encoder).
    uint8_t stepSeconds(uint8_t v, uint8_t lo, uint8_t hi, int dir, bool wrap) {
        if(dir > 0) {
            if(v < lo) return lo;
            if(v >= hi) return wrap ? lo : hi;
            return v + 1;
        }
        if(v > hi) return hi;
        if(v <= lo) return wrap ? hi : lo;
        return v - 1;
    }

    // Next (dir > 0) or previous preset, same wrap rule as above
    template<typename T, size_t N>
    T nextStep(const T (&steps)[N], T current, int dir, bool wrap) {
        // small epsilon so float values from flash/serial step cleanly
        const T eps = (T)0.001;
        if(dir > 0) {
            for(size_t i = 0; i < N; i++) {
                if(steps[i] > current + eps) return steps[i];
            }
            return wrap ? steps[0] : steps[N - 1];
        }
        for(size_t i = N; i-- > 0;) {
            if(steps[i] + eps < current) return steps[i];
        }
        return wrap ? steps[N - 1] : steps[0];
    }

    // Rotation and theme first: they are the ones changed most often
    // Threshold and shot alert next: the ones set when moving to a new machine
    enum Page { PAGE_ROTATE = 0, PAGE_THEME, PAGE_THRESH, PAGE_ALERT, PAGE_START, PAGE_STOP, PAGE_GREEN, PAGE_ORANGE, PAGE_TARGET, PAGE_COUNT };

    // Rotation page choices: 0..3 = 0/90/180/270 degrees, 4 = Auto A, 5 = Auto B
    constexpr int ROT_CHOICES = 6;
    int rotChoice = 0;
    // Rotation showing when the menu was opened (assumed to look right)
    uint16_t rotationAtEntry = 0;

    int choiceFromSettings() {
        if(Settings::display.autoMode == 1) return 4;
        if(Settings::display.autoMode == 2) return 5;
        return Settings::display.rotation / 90;
    }

    uint16_t previewRotation() {
        return rotChoice < 4 ? rotChoice * 90 : rotationAtEntry;
    }
    enum Press { PRESS_NONE, PRESS_SHORT, PRESS_LONG, PRESS_SAVE };

    volatile bool latched = false;

    TextLabel pageLabel(120, 62);
    TextLabel titleLabel(120, 105);
    TextLabel valueLabel(120, 150);
    TextLabel hintLabel(120, 195);

    Press pollButton() {
        bool tapSeen = SettingsMenu::takeLatchedPress();
        if(!SettingsMenu::buttonPressed()) {
            // A tap that happened while the screen was busy (live level
            // measured or text drawn)
            return tapSeen ? PRESS_SHORT : PRESS_NONE;
        }
        unsigned long t0 = millis();
        bool longShown = false;
        while(SettingsMenu::buttonPressed()) {
            unsigned long held = millis() - t0;
            if(held >= SETTINGS_SAVE_HOLD_MS) {
                // Very long hold: save and exit from any page
                hintLabel.show("Save", GREEN);
                while(SettingsMenu::buttonPressed()) sleep_ms(10);
                SettingsMenu::takeLatchedPress();  // the hold itself, not a new tap
                return PRESS_SAVE;
            }
            if(held >= SETTINGS_LONG_PRESS_MS && !longShown) {
                // Feedback: release now for the next page, keep holding to save
                hintLabel.show("next", WHITE);
                longShown = true;
            }
            sleep_ms(10);
        }
        // The press we just handled may have been latched while the hint
        // was drawn; don't count it again as a new tap
        SettingsMenu::takeLatchedPress();
        if(longShown) return PRESS_LONG;
        // A tap that started while the screen was busy counts even if only
        // its last few ms are left
        return (tapSeen || millis() - t0 >= 15) ? PRESS_SHORT : PRESS_NONE;
    }

    void clearLabels() {
        pageLabel.hide();
        titleLabel.hide();
        valueLabel.hide();
        hintLabel.hide();
    }

    // Turns the whole screen if needed. Returns true if it was turned
    // (labels are then cleared and must be drawn again).
    bool applyRotation(uint16_t rotation) {
        if(Display::getRotation() == rotation) return false;
        clearLabels();
        Display::setRotation(rotation);
        Display::clear(BLACK);
        return true;
    }

    void drawPage(Page page) {
        char buf[24];
        snprintf(buf, sizeof(buf), "%d/%d", (int)page + 1, (int)PAGE_COUNT);
        pageLabel.show(buf, GRAY);

        switch(page) {
            case PAGE_THRESH:
                titleLabel.show("Threshold", CYAN);
                snprintf(buf, sizeof(buf), "%.2f", Settings::current.vibThresh);
                break;
            case PAGE_ALERT:
                titleLabel.show("Alert at", YELLOW);
                if(Settings::current.alertSec) snprintf(buf, sizeof(buf), "%u s", Settings::current.alertSec);
                else snprintf(buf, sizeof(buf), "Off");
                break;
            case PAGE_START:
                titleLabel.show("Start delay", CYAN);
                snprintf(buf, sizeof(buf), "%.1f s", Settings::current.startDebounceMs / 1000.0f);
                break;
            case PAGE_STOP:
                titleLabel.show("Stop delay", CYAN);
                snprintf(buf, sizeof(buf), "%.2f s", Settings::current.stopDelayMs / 1000.0f);
                break;
            case PAGE_GREEN:
                titleLabel.show("Green until", GREEN);
                snprintf(buf, sizeof(buf), "%u s", Settings::current.greenEndSec);
                break;
            case PAGE_ORANGE:
                titleLabel.show("Orange until", 0xFD20);
                snprintf(buf, sizeof(buf), "%u s", Settings::current.orangeEndSec);
                break;
            case PAGE_TARGET:
                titleLabel.show("Ring full at", RED);
                snprintf(buf, sizeof(buf), "%u s", Settings::current.targetSec);
                break;
            case PAGE_THEME:
                titleLabel.show("Theme", CYAN);
                snprintf(buf, sizeof(buf), "%s", Themes::active().name);
                break;
            case PAGE_ROTATE:
                titleLabel.show("Rotation", CYAN);
                if(rotChoice < 4) snprintf(buf, sizeof(buf), "%d", rotChoice * 90);
                else snprintf(buf, sizeof(buf), "Auto %c", rotChoice == 4 ? 'A' : 'B');
                break;
            default:
                break;
        }
        valueLabel.show(buf, WHITE);
    }

    // One step of the current setting: dir > 0 = next value, dir < 0 =
    // previous value. Button taps wrap around, the encoder stops at the ends
    // (theme and rotation always go round).
    void stepValue(Page page, int dir, bool wrap) {
        ShotSettings& c = Settings::current;
        switch(page) {
            case PAGE_THRESH:
                c.vibThresh = nextStep(THRESH_STEPS, c.vibThresh, dir, wrap);
                break;
            case PAGE_ALERT:
                c.alertSec = stepAlert(c.alertSec, dir, wrap);
                break;
            case PAGE_START:
                c.startDebounceMs = nextStep(START_STEPS, c.startDebounceMs, dir, wrap);
                break;
            case PAGE_STOP:
                c.stopDelayMs = nextStep(STOP_STEPS, c.stopDelayMs, dir, wrap);
                break;
            case PAGE_GREEN:
                Settings::current.greenEndSec = stepSeconds(Settings::current.greenEndSec, GREEN_MIN, GREEN_MAX, dir, wrap);
                // Push later zones out of the way so the order stays valid
                if(Settings::current.orangeEndSec <= Settings::current.greenEndSec)
                    Settings::current.orangeEndSec = Settings::current.greenEndSec + 1;
                if(Settings::current.targetSec < Settings::current.orangeEndSec)
                    Settings::current.targetSec = Settings::current.orangeEndSec;
                break;
            case PAGE_ORANGE:
                Settings::current.orangeEndSec = stepSeconds(Settings::current.orangeEndSec, ORANGE_MIN, ORANGE_MAX, dir, wrap);
                if(Settings::current.targetSec < Settings::current.orangeEndSec)
                    Settings::current.targetSec = Settings::current.orangeEndSec;
                break;
            case PAGE_TARGET:
                Settings::current.targetSec = stepSeconds(Settings::current.targetSec, TARGET_MIN, TARGET_MAX, dir, wrap);
                break;
            case PAGE_THEME:
                Settings::current.theme = (Settings::current.theme + (dir > 0 ? 1 : Themes::COUNT - 1)) % Themes::COUNT;
                break;
            case PAGE_ROTATE:
                // The preview is applied by the caller, once per input
                rotChoice = (rotChoice + (dir > 0 ? 1 : ROT_CHOICES - 1)) % ROT_CHOICES;
                break;
            default:
                break;
        }
        // Lowering a zone below an earlier one pulls the earlier one down
        Settings::clamp();
    }

    // Applies one input's worth of steps and redraws the page
    void changeValue(Page page, int steps, bool wrap) {
        int dir = steps > 0 ? 1 : -1;
        for(int i = 0; i < abs(steps); i++) stepValue(page, dir, wrap);
        // Preview: the menu itself turns so the right rotation is easy to spot
        if(page == PAGE_ROTATE) applyRotation(previewRotation());
        drawPage(page);
    }

    // Encoder push: short = next setting, held ENC_LONG_PRESS_MS = save and exit
    Press pollEncoderPush() {
        if(!Encoder::pushed()) return PRESS_NONE;
        unsigned long t0 = millis();
        bool saveShown = false;
        while(Encoder::pushed()) {
            if(!saveShown && millis() - t0 >= ENC_LONG_PRESS_MS) {
                hintLabel.show("Save", GREEN);
                saveShown = true;
            }
            sleep_ms(10);
        }
        // Turns made while pushing are not meant as value changes
        Encoder::clearSteps();
        return saveShown ? PRESS_SAVE : PRESS_LONG;
    }

}

namespace SettingsMenu {

bool buttonPressed() {
    return Buttons::aPressed();
}

void sampleButton() {
    if(buttonPressed()) latched = true;
}

bool takeLatchedPress() {
    bool was = latched;
    latched = false;
    return was;
}

void run() {
    ShotSettings backup = Settings::current;
    DisplaySettings displayBackup = Settings::display;
    rotationAtEntry = Display::getRotation();
    rotChoice = choiceFromSettings();
    Encoder::clearSteps();
    Page page = PAGE_ROTATE;
    unsigned long tLastInput = millis();
    unsigned long tLastShow = 0;
    unsigned long tLastSample = 0;
    // Live level on the Threshold page waits until this time
    unsigned long tLiveResume = 0;
    Page livePage = PAGE_COUNT;
    bool saved = false;

    takeLatchedPress();

    Display::clear(BLACK);
    drawPage(page);

    while(true) {
        SerialConsole::poll();

        Press press = pollButton();
        // External button B: tap = next setting (same as a long press of A)
        if(press == PRESS_NONE && Buttons::bPressed()) {
            Buttons::waitRelease();
            press = PRESS_LONG;
        }
        // Encoder push: next setting, or hold to save
        if(press == PRESS_NONE) press = pollEncoderPush();
        if(press != PRESS_NONE) tLastInput = millis();

        // Encoder turn: change the value either way
        int steps = Encoder::takeSteps();
        if(steps != 0 && press == PRESS_NONE) {
            tLastInput = millis();
            changeValue(page, steps, false);
        }

        if(press == PRESS_SHORT) {
            changeValue(page, 1, true);
        } else if(press == PRESS_LONG || press == PRESS_SAVE) {
            hintLabel.hide();
            page = (Page)(page + 1);
            if(page >= PAGE_COUNT || press == PRESS_SAVE) {
                hintLabel.show("...", WHITE);
                DisplaySettings& d = Settings::display;
                if(rotChoice < 4) {
                    d.autoMode = 0;
                    d.rotation = rotChoice * 90;
                    Orientation::calibrate(d.rotation);
                } else {
                    // Calibrate auto mode against the rotation that was
                    // showing when the menu was opened
                    d.autoMode = (rotChoice == 4) ? 1 : 2;
                    d.rotation = rotationAtEntry;
                    Orientation::calibrate(rotationAtEntry);
                }
                Settings::save();
                saved = true;
                break;
            }
            drawPage(page);
        }

        if(millis() - tLastInput > SETTINGS_MENU_TIMEOUT_MS) break;

        // Live vibration level on the Threshold page. It never blocks:
        // one sensor sample per pass, so a BOOT tap is seen exactly as on
        // the other pages. It pauses while the value is being changed.
        if(page == PAGE_THRESH) {
            unsigned long now = millis();
            if(livePage != PAGE_THRESH) {
                Vibration::liveReset();
                tLiveResume = now;
            }
            if(livePage == PAGE_THRESH && (press != PRESS_NONE || steps != 0)) {
                tLiveResume = now + THRESH_LIVE_PAUSE_MS;
            }
            if((long)(now - tLiveResume) >= 0) {
                if(now - tLastSample >= IMU_READ_DELAY_MS) {
                    tLastSample = now;
                    Vibration::liveSample();
                }
                float level;
                if(now - tLastShow >= THRESH_LIVE_INTERVAL_MS && Vibration::liveLevel(level)) {
                    tLastShow = now;
                    char buf[16];
                    snprintf(buf, sizeof(buf), "now %.2f", level);
                    hintLabel.show(buf, level > Settings::current.vibThresh ? GREEN : GRAY);
                }
            }
        }
        livePage = page;
        sleep_ms(5);
    }

    clearLabels();
    if(saved) {
        applyRotation(Settings::display.autoMode ? rotationAtEntry : Settings::display.rotation);
        valueLabel.show("Saved", GREEN);
    } else {
        Settings::current = backup;
        Settings::display = displayBackup;
        applyRotation(rotationAtEntry);
        valueLabel.show("Cancelled", GRAY);
    }
    sleep_ms(1000);
    valueLabel.hide();
}

}
