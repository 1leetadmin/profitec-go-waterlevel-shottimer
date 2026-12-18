// Screen, pages, settings menu and the auto-calibration wizard.
#pragma once
#include <Arduino.h>

namespace Ui {
    void begin();            // screen on, splash
    void loop();             // input + drawing; call every main loop pass
    bool calibrating();      // shot detection pauses while true
    void wake();             // screen on (pump, web activity)
    void applyDisplaySettings();   // after settings change from the web
    uint32_t warmupLeftS();  // seconds until READY (0 = ready/off)
    uint32_t onSinceS();
    void renderNow();        // draw a frame now (used during wireless updates)
}
