// Screen (320x240 landscape), touch pages, settings, auto-calibration wizard
// and touch calibration.
#pragma once
#include <Arduino.h>

namespace Ui {
    void begin();            // screen on, splash
    void loop();             // input + drawing; call every main loop pass
    bool calibrating();      // shot detection pauses while true
    void wake();             // screen on (pump, web activity)
    bool asleep();           // backlight off after the idle time
    bool nightTime();        // inside the night-dimming hours
    void applyDisplaySettings();   // after settings change from the web
    void startTouchCalibration();
    uint32_t warmupLeftS();  // seconds until READY (0 = ready/off)
    uint32_t onSinceS();
    void renderNow();
    void looksChanged();     // the list of look files changed
    int themeCount();        // themes table (ui.cpp), for the web page
    const char* themeName(int i);
    String setThemes(const String& json);   // save + load /themes.json, returns a message
    String themesFile();        // draw a frame now (used during wireless updates)
}
