#include <Arduino.h>
#include <encoder.h>
#include <config.h>

namespace {

    // Quadrature state table: index = (previous AB << 2) | current AB.
    // +1 / -1 for a valid quarter step, 0 for no change or an invalid
    // jump (both lines changed at once: bounce, ignored).
    const int8_t QUAD_TABLE[16] = {
         0, -1, +1,  0,
        +1,  0,  0, -1,
        -1,  0,  0, +1,
         0, +1, -1,  0
    };

    volatile uint8_t abState = 0;
    // Quarter steps counted by the interrupt
    volatile int32_t quarterSteps = 0;
    // Quarter steps already reported as detents
    int32_t reportedQuarters = 0;

    // Push switch (same debounce scheme as src/buttons.cpp)
    bool swPressed = false;
    unsigned long swLastActive = 0;
    volatile bool swLatched = false;
    volatile unsigned long swLastEdge = 0;

    inline uint8_t readAB() {
        uint8_t a = digitalRead(ENC_A_PIN) ? 1 : 0;
        uint8_t b = digitalRead(ENC_B_PIN) ? 1 : 0;
        return (a << 1) | b;
    }

    void isrAB() {
        uint8_t now = readAB();
        int8_t d = QUAD_TABLE[(abState << 2) | now];
        abState = now;
        quarterSteps += d;
    }

    inline bool swRaw() {
        return !digitalRead(ENC_SW_PIN);
    }

    void isrSW() {
        unsigned long now = millis();
        if(swRaw() && now - swLastEdge >= EXT_BUTTON_DEBOUNCE_MS) swLatched = true;
        swLastEdge = now;
    }
}

namespace Encoder {

bool enabled() {
    return ENC_A_PIN >= 0 && ENC_B_PIN >= 0;
}

void init() {
    if(ENC_POWER_PIN >= 0) {
        // Supplies the pull-up resistors on a KY-040 style module (3.3 V)
        pinMode(ENC_POWER_PIN, OUTPUT);
        digitalWrite(ENC_POWER_PIN, HIGH);
        sleep_ms(2);
    }
    if(enabled()) {
        pinMode(ENC_A_PIN, INPUT_PULLUP);
        pinMode(ENC_B_PIN, INPUT_PULLUP);
        sleep_ms(1);
        abState = readAB();
        attachInterrupt(digitalPinToInterrupt(ENC_A_PIN), isrAB, CHANGE);
        attachInterrupt(digitalPinToInterrupt(ENC_B_PIN), isrAB, CHANGE);
    }
    if(ENC_SW_PIN >= 0) {
        pinMode(ENC_SW_PIN, INPUT_PULLUP);
        swLastEdge = millis();
        attachInterrupt(digitalPinToInterrupt(ENC_SW_PIN), isrSW, CHANGE);
    }
}

int takeSteps() {
    if(!enabled()) return 0;
    noInterrupts();
    int32_t q = quarterSteps;
    interrupts();
    // Whole detents since the last report; the remainder (a half-turned
    // detent) is kept for next time
    int32_t diff = q - reportedQuarters;
    int steps = diff / ENC_STEPS_PER_DETENT;
    reportedQuarters += steps * ENC_STEPS_PER_DETENT;
    return ENC_REVERSE ? -steps : steps;
}

void clearSteps() {
    noInterrupts();
    int32_t q = quarterSteps;
    interrupts();
    // Snap to the nearest detent so the next click counts as one
    int32_t rem = q % ENC_STEPS_PER_DETENT;
    reportedQuarters = q - rem;
    if(rem > ENC_STEPS_PER_DETENT / 2) reportedQuarters += ENC_STEPS_PER_DETENT;
    if(rem < -ENC_STEPS_PER_DETENT / 2) reportedQuarters -= ENC_STEPS_PER_DETENT;
}

bool pushed() {
    if(ENC_SW_PIN < 0) return false;
    unsigned long now = millis();
    if(swRaw()) {
        swPressed = true;
        swLastActive = now;
    }
    if(swLatched) {
        swLatched = false;
        if(!swPressed) {
            swPressed = true;
            swLastActive = now;
        }
    }
    if(swPressed && now - swLastActive >= EXT_BUTTON_RELEASE_MS) swPressed = false;
    return swPressed;
}

void waitRelease() {
    while(pushed()) sleep_ms(10);
}

}
