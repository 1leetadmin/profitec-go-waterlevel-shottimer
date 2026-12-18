#include <Arduino.h>
#include <buttons.h>
#include <config.h>
#include <encoder.h>

namespace {

    struct ExtButton {
        int pin = -1;
        // Debounced state
        bool pressed = false;
        // Last time the raw input read "pressed"
        unsigned long tLastActive = 0;
        // Set by the interrupt on a clean press edge, cleared when read
        volatile bool latched = false;
        volatile unsigned long tLastEdge = 0;
    };

    ExtButton btnA;
    ExtButton btnB;

    inline bool rawActive(const ExtButton& b) {
        bool level = digitalRead(b.pin);
        return EXT_BUTTON_ACTIVE_LOW ? !level : level;
    }

    // On every edge: a press edge only counts if the line was quiet for the
    // debounce time before it. Contact bounce (on press and on release) comes
    // in bursts of edges a few ms apart, so it is ignored.
    void onEdge(ExtButton& b) {
        unsigned long now = millis();
        if(rawActive(b) && now - b.tLastEdge >= EXT_BUTTON_DEBOUNCE_MS) {
            b.latched = true;
        }
        b.tLastEdge = now;
    }

    void isrA() { onEdge(btnA); }
    void isrB() { onEdge(btnB); }

    void setup(ExtButton& b, int pin, void (*isr)()) {
        b.pin = pin;
        if(pin < 0) return;
        pinMode(pin, EXT_BUTTON_ACTIVE_LOW ? INPUT_PULLUP : INPUT_PULLDOWN);
        b.tLastEdge = millis();
        attachInterrupt(digitalPinToInterrupt(pin), isr, CHANGE);
    }

    // Press is seen at once; release only after the input has been
    // released for the whole debounce time, so bounce can't split a press.
    bool read(ExtButton& b) {
        if(b.pin < 0) return false;
        unsigned long now = millis();
        if(rawActive(b)) {
            b.pressed = true;
            b.tLastActive = now;
        }
        if(b.latched) {
            // A tap that was over before we looked: report it as a short press
            b.latched = false;
            if(!b.pressed) {
                b.pressed = true;
                b.tLastActive = now;
            }
        }
        if(b.pressed && now - b.tLastActive >= EXT_BUTTON_RELEASE_MS) {
            b.pressed = false;
        }
        return b.pressed;
    }
}

namespace Buttons {

void init() {
    setup(btnA, EXT_BUTTON_A_PIN, isrA);
    setup(btnB, EXT_BUTTON_B_PIN, isrB);
}

bool aPressed() {
    // Read the external button first so its latch is always serviced
    bool ext = read(btnA);
    return ext || BOOTSEL;
}

bool bPressed() {
    return read(btnB);
}

void waitRelease() {
    // The encoder's push switch counts as a button here too
    while(aPressed() || bPressed() || Encoder::pushed()) sleep_ms(10);
}

}
