#include <settingsmenu.h>
#include <settings.h>
#include <vibration.h>
#include <serialconsole.h>
#include <textlabel.h>
#include <display.h>
#include <config.h>
#include <Arduino.h>
#include <stdio.h>

namespace {
    // Presets the tap cycles through. Serial allows any value in range.
    const float THRESH_STEPS[] = {0.10f, 0.15f, 0.20f, 0.25f, 0.30f, 0.40f, 0.50f,
                                  0.60f, 0.75f, 1.00f, 1.25f, 1.50f, 2.00f, 3.00f};
    const uint16_t START_STEPS[] = {0, 500, 1000, 1500, 2000, 2500, 3000, 4000, 5000};
    const uint16_t STOP_STEPS[] = {250, 500, 750, 1000, 1500, 2000, 3000, 4000, 5000};

    template<typename T, size_t N>
    T nextStep(const T (&steps)[N], T current) {
        for(size_t i = 0; i < N; i++) {
            // small epsilon so float values from flash/serial step cleanly
            if(steps[i] > current + (T)0.001) return steps[i];
        }
        return steps[0];
    }

    enum Page { PAGE_THRESH = 0, PAGE_START, PAGE_STOP, PAGE_COUNT };
    enum Press { PRESS_NONE, PRESS_SHORT, PRESS_LONG };

    TextLabel pageLabel(120, 62);
    TextLabel titleLabel(120, 105);
    TextLabel valueLabel(120, 150);
    TextLabel hintLabel(120, 195);

    Press pollButton() {
        if(!SettingsMenu::buttonPressed()) return PRESS_NONE;
        unsigned long t0 = millis();
        while(SettingsMenu::buttonPressed()) {
            if(millis() - t0 >= SETTINGS_LONG_PRESS_MS) {
                // Give feedback right away, then wait for release
                hintLabel.show("...", WHITE);
                while(SettingsMenu::buttonPressed()) sleep_ms(10);
                return PRESS_LONG;
            }
            sleep_ms(10);
        }
        return (millis() - t0 >= 30) ? PRESS_SHORT : PRESS_NONE;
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
            default:
                break;
        }
        Settings::clamp();
    }

    void clearLabels() {
        pageLabel.hide();
        titleLabel.hide();
        valueLabel.hide();
        hintLabel.hide();
    }
}

namespace SettingsMenu {

bool buttonPressed() {
    return BOOTSEL;
}

void run() {
    ShotSettings backup = Settings::current;
    Page page = PAGE_THRESH;
    unsigned long tLastInput = millis();
    unsigned long tLastMeasure = 0;
    bool saved = false;

    Display::clear(BLACK);
    drawPage(page);

    while(true) {
        SerialConsole::poll();

        Press press = pollButton();
        if(press != PRESS_NONE) tLastInput = millis();

        if(press == PRESS_SHORT) {
            stepValue(page);
            drawPage(page);
        } else if(press == PRESS_LONG) {
            hintLabel.hide();
            page = (Page)(page + 1);
            if(page >= PAGE_COUNT) {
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
        valueLabel.show("Saved", GREEN);
    } else {
        Settings::current = backup;
        valueLabel.show("Cancelled", GRAY);
    }
    sleep_ms(1000);
    valueLabel.hide();
}

}
