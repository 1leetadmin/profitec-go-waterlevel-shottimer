// CYD onboard extras: RGB status LED, speaker beeps, LDR auto-brightness.
#pragma once
#include <Arduino.h>

namespace Extras {
    void begin();
    void loop();                 // LED colour, beep sequencer, light sensor
    // Beeps (quietly ignored when beeps are off or during night hours)
    enum Beep { B_CLICK, B_START, B_TARGET, B_END, B_READY, B_SAVED, B_ERROR, B_PRE };
    void beep(Beep b);
    void testBeep();             // plays even at night (from the menu)
    int ldrRaw();                // smoothed light sensor reading (0..4095)
    // 0..1 multiplier for the backlight from the light sensor (1 = off/bright)
    float ambientFactor();
}
