#include "encoder.h"
#include "config.h"

namespace {
    volatile int32_t quarter = 0;
    volatile uint8_t prevState = 0;
    volatile uint32_t activity = 0;
    portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
    int32_t consumed = 0;

    // Quadrature table: index = prev<<2 | now, value = -1/0/+1
    const int8_t TABLE[16] = {0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0};

    void IRAM_ATTR isr() {
        uint8_t now = (digitalRead(PIN_ENC_CLK) << 1) | digitalRead(PIN_ENC_DT);
        portENTER_CRITICAL_ISR(&mux);
        quarter += TABLE[(prevState << 2) | now];
        prevState = now;
        portEXIT_CRITICAL_ISR(&mux);
        activity = millis();
    }

    // switch state machine (polled)
    bool down = false;
    uint32_t downAt = 0;
    uint32_t lastChange = 0;
    bool longSent = false;
    Encoder::Event pending = Encoder::NONE;

    void pollSwitch() {
        bool raw = digitalRead(PIN_ENC_SW) == LOW;
        uint32_t now = millis();
        if(raw != down && now - lastChange >= ENC_DEBOUNCE_MS) {
            lastChange = now;
            down = raw;
            activity = now;
            if(down) {
                downAt = now;
                longSent = false;
            } else if(!longSent) {
                pending = Encoder::PRESS;
            }
        }
        if(down && !longSent && now - downAt >= ENC_LONG_PRESS_MS) {
            longSent = true;
            pending = Encoder::LONG_PRESS;
        }
    }
}

namespace Encoder {

void begin() {
    pinMode(PIN_ENC_CLK, INPUT_PULLUP);
    pinMode(PIN_ENC_DT, INPUT_PULLUP);
    pinMode(PIN_ENC_SW, INPUT_PULLUP);
    prevState = (digitalRead(PIN_ENC_CLK) << 1) | digitalRead(PIN_ENC_DT);
    attachInterrupt(PIN_ENC_CLK, isr, CHANGE);
    attachInterrupt(PIN_ENC_DT, isr, CHANGE);
}

int takeSteps() {
    pollSwitch();
    portENTER_CRITICAL(&mux);
    int32_t q = quarter;
    portEXIT_CRITICAL(&mux);
    int32_t detents = q / ENC_STEPS_PER_DETENT;
    int steps = detents - consumed;
    consumed = detents;
    return steps;
}

Event takeEvent() {
    pollSwitch();
    Event e = pending;
    pending = NONE;
    return e;
}

bool held() {
    pollSwitch();
    return down;
}

uint32_t lastActivity() { return activity; }

}
