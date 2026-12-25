// XPT2046 resistive touch on the CYD (own SPI bus). Turns raw readings into
// screen coordinates (landscape 320x240, following the rotation setting) and
// simple events: tap, long press, drag.
#pragma once
#include <Arduino.h>

namespace Touch {
    enum Event { NONE, DOWN, TAP, LONG, DRAG, SWIPE };
    struct Info {
        Event ev;
        int x, y;        // screen position (TAP/LONG: where the finger went down)
        int dy;          // DRAG: pixels moved since the last DRAG event
                         // SWIPE: dy = sideways distance of a finished sideways drag (+ = to the right)
    };
    void begin();
    Info poll();                 // call every loop pass
    bool down();                 // finger on the screen now
    int curX();
    int curY();
    uint32_t heldMs();           // how long the current touch has lasted
    uint32_t lastActivity();
    // raw reading (for calibration). false if not touched
    bool raw(int& rx, int& ry);
    void setRotation(uint8_t r);  // 0 or 1 (landscape / upside down)
    // calibration: three screen points (current rotation) and their raw readings
    bool solveCalibration(const int sx[3], const int sy[3], const int rx[3], const int ry[3]);
    void useDefaultCalibration();
}
