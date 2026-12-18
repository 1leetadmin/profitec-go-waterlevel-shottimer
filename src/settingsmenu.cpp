#include <settingsmenu.h>
#include <buttons.h>
#include <settings.h>
#include <vibration.h>
#include <serialconsole.h>
#include <textlabel.h>
#include <display.h>
#include <orientation.h>
#include <config.h>
#include <themes.h>
#include <Arduino.h>
#include <stdio.h>

namespace {
    // Presets the tap cycles through. Serial allows any value in range.
    const float THRESH_STEPS[] = {0.10f, 0.15f, 0.20f, 0.25f, 0.30f, 0.40f, 0.50f,
                                  0.60f, 0.75f, 1.00f, 1.25f, 1.50f, 2.00f, 3.00f};
    const uint16_t START_STEPS[] = {0, 500, 1000, 1500, 2000, 2500, 3000, 4000, 5000};
    const uint16_t STOP_STEPS[] = {250, 500, 750, 1000, 1500, 2000, 3000, 4000, 5000};

    // Zone limits step by one second inside these windows and wrap around
    const uint8_t GREEN_MIN = 10, GREEN_MAX = 30;
    const uint8_t ORANGE_MIN = 15, ORANGE_MAX = 35;
    const uint8_t TARGET_MIN = 20, TARGET_MAX = 45;

    uint8_t stepSeconds(uint8_t v, uint8_t lo, uint8_t hi) {
        return (v < lo || v >= hi) ? lo : v + 1;
    }

    template<typename T, size_t N>
    T nextStep(const T (&steps)[N], T current) {
        for(size_t i = 0; i < N; i++) {
            // small epsilon so float values from flash/serial step cleanly
            if(steps[i] > current + (T)0.001) return steps[i];
        }
        return steps[0];
    }

    // Rotation and theme first: they are the ones changed most often
    enum Page { PAGE_ROTATE = 0, PAGE_THEME, PAGE_THRESH, PAGE_START, PAGE_STOP, PAGE_GREEN, PAGE_ORANGE, PAGE_TARGET, PAGE_COUNT };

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
            // A tap that happened while the live level was being measured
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
                return PRESS_SAVE;
            }
            if(held >= SETTINGS_LONG_PRESS_MS && !longShown) {
                // Feedback: release now for the next page, keep holding to save
                hintLabel.show("next", WHITE);
                longShown = true;
            }
            sleep_ms(10);
        }
        if(longShown) return PRESS_LONG;
        return (millis() - t0 >= 30) ? PRESS_SHORT : PRESS_NONE;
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

    void stepValue(Page page) {
        switch(page) {
            case PAGE_THRESH:
                Settings::current.vibThresh = nextStep(THRESH_STEPS, Settings::current.vibThresh);
                break;
            case PAGE_START:
                Settings::current.startDebounceMs = nextStep(START_STEPS, Settings::current.startDebounceMs);
                break;
            case PAGE_STOP:
                Settings::current.stopDelayMs = nextStep(STOP_STEPS, Settings::current.stopDelayMs);
                break;
            case PAGE_GREEN:
                Settings::current.greenEndSec = stepSeconds(Settings::current.greenEndSec, GREEN_MIN, GREEN_MAX);
                // Push later zones out of the way so the order stays valid
                if(Settings::current.orangeEndSec <= Settings::current.greenEndSec)
                    Settings::current.orangeEndSec = Settings::current.greenEndSec + 1;
                if(Settings::current.targetSec < Settings::current.orangeEndSec)
                    Settings::current.targetSec = Settings::current.orangeEndSec;
                break;
            case PAGE_ORANGE:
                Settings::current.orangeEndSec = stepSeconds(Settings::current.orangeEndSec, ORANGE_MIN, ORANGE_MAX);
                if(Settings::current.targetSec < Settings::current.orangeEndSec)
                    Settings::current.targetSec = Settings::current.orangeEndSec;
                break;
            case PAGE_TARGET:
                Settings::current.targetSec = stepSeconds(Settings::current.targetSec, TARGET_MIN, TARGET_MAX);
                break;
            case PAGE_THEME:
                Settings::current.theme = (Settings::current.theme + 1) % Themes::COUNT;
                break;
            case PAGE_ROTATE:
                rotChoice = (rotChoice + 1) % ROT_CHOICES;
                // Preview: the menu itself turns so the right one is easy to spot
                applyRotation(previewRotation());
                break;
            default:
                break;
        }
        Settings::clamp();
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
    Page page = PAGE_ROTATE;
    unsigned long tLastInput = millis();
    unsigned long tLastMeasure = 0;
    bool saved = false;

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
        if(press != PRESS_NONE) tLastInput = millis();

        if(press == PRESS_SHORT) {
            stepValue(page);
            drawPage(page);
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

        // Live vibration level on the threshold page
        if(page == PAGE_THRESH && millis() - tLastMeasure > 250) {
            tLastMeasure = millis();
            float level = Vibration::measure();
            char buf[16];
            snprintf(buf, sizeof(buf), "now %.2f", level);
            hintLabel.show(buf, level > Settings::current.vibThresh ? GREEN : GRAY);
        } else {
            sleep_ms(10);
        }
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
