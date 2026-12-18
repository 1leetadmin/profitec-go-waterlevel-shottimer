// KY-040 rotary encoder with push switch.
#pragma once
#include <Arduino.h>

namespace Encoder {
    enum Event { NONE, PRESS, LONG_PRESS };
    void begin();
    int takeSteps();        // detents turned since last call (+ = clockwise)
    Event takeEvent();      // press events (PRESS on release, LONG_PRESS at hold)
    bool held();            // switch currently down
    uint32_t lastActivity();
}
