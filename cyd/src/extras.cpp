#include "extras.h"
#include "config.h"
#include "settings.h"
#include "shot.h"
#include "ui.h"
#include "net.h"

namespace {
    // ---------- RGB LED (active low) ----------
    void ledWrite(uint8_t r, uint8_t g, uint8_t b) {
        static uint32_t last = 0xFFFFFFFF;
        uint32_t v = ((uint32_t)r << 16) | (g << 8) | b;
        if(v == last) return;
        last = v;
        ledcWrite(PIN_LED_R, 255 - r);
        ledcWrite(PIN_LED_G, 255 - g);
        ledcWrite(PIN_LED_B, 255 - b);
    }

    void zoneRgb(int z, uint8_t& r, uint8_t& g, uint8_t& b) {
        if(z == 0) { r = 0; g = 255; b = 0; }
        else if(z == 1) { r = 255; g = 90; b = 0; }
        else { r = 255; g = 0; b = 0; }
    }

    void updateLed() {
        uint8_t r = 0, g = 0, b = 0;
        float k = Store::s.ledBright / 100.0f;
        uint32_t now = millis();
        // slow "breathing" 0.15..1 over 3 s
        float breathe = 0.15f + 0.85f * (0.5f - 0.5f * cosf((now % 3000) * 2 * PI / 3000.0f));
        Shot::State st = Shot::state();
        if(!Store::s.led || Net::updating()) {
            // off (during updates too)
        } else if(st == Shot::RUNNING || st == Shot::ARMING) {
            zoneRgb(Store::zoneOf(Shot::elapsedS()), r, g, b);
        } else if(st == Shot::RESULT) {
            if(Shot::lastWasFlush()) { r = g = b = 60; }
            else zoneRgb(Store::resultZoneOf(Shot::elapsedS()), r, g, b);
        } else if(Ui::calibrating()) {
            b = 255; k *= breathe;
        } else if(Ui::asleep()) {
            // screen asleep: LED off too
        } else if(Net::apMode()) {
            b = 255; g = 60;
        } else if(Store::s.warmupMin > 0 && Ui::warmupLeftS() > 0) {
            r = 255; g = 70; k *= breathe;
        } else if(Shot::dueCount() > 0) {
            r = 200; b = 255; k *= ((now / 1000) % 2) ? 1.0f : 0.2f;
        } else {
            g = 255; k *= 0.35f;             // ready: soft green
        }
        if(Ui::nightTime() && st != Shot::RUNNING) k *= 0.3f;
        ledWrite(r * k, g * k, b * k);
    }

    // ---------- speaker ----------
    struct Note { uint16_t hz; uint16_t ms; };
    Note queue[12];
    int qLen = 0, qPos = 0;
    uint32_t noteEnd = 0;
    bool playing = false;

    void toneOn(uint16_t hz) {
        if(hz == 0) { ledcWrite(PIN_SPEAKER, 0); return; }
        ledcChangeFrequency(PIN_SPEAKER, hz, 8);
        // loudness via duty cycle: 50 % = loudest square wave
        ledcWrite(PIN_SPEAKER, Store::s.beep >= 2 ? 128 : 10);
    }

    void play(const Note* n, int count, bool force) {
        if(!force && (Store::s.beep == 0 || Ui::nightTime())) return;
        if(force && Store::s.beep == 0) return;
        qLen = min(count, 12);
        memcpy(queue, n, qLen * sizeof(Note));
        qPos = 0;
        playing = true;
        noteEnd = 0;
    }

    void updateSpeaker() {
        if(!playing) return;
        uint32_t now = millis();
        if(noteEnd && (int32_t)(now - noteEnd) < 0) return;
        if(qPos >= qLen) {
            toneOn(0);
            playing = false;
            return;
        }
        toneOn(queue[qPos].hz);
        noteEnd = now + queue[qPos].ms;
        qPos++;
    }

    // ---------- light sensor ----------
    float ldrAvg = -1;
    float ldrLo = 4095, ldrHi = 0;
    uint32_t lastLdr = 0;

    void updateLdr() {
        if(millis() - lastLdr < 200) return;
        lastLdr = millis();
        int v = analogRead(PIN_LDR);
        ldrAvg = ldrAvg < 0 ? v : ldrAvg * 0.9f + v * 0.1f;
        // learn the range seen, and let it relax slowly so it adapts
        if(ldrAvg < ldrLo) ldrLo = ldrAvg;
        if(ldrAvg > ldrHi) ldrHi = ldrAvg;
        ldrLo += (ldrAvg - ldrLo) * 0.0005f;
        ldrHi += (ldrAvg - ldrHi) * 0.0005f;
    }
}

namespace Extras {

void begin() {
    ledcAttachChannel(PIN_LED_R, 5000, 8, CH_LED_R);
    ledcAttachChannel(PIN_LED_G, 5000, 8, CH_LED_G);
    ledcAttachChannel(PIN_LED_B, 5000, 8, CH_LED_B);
    ledWrite(0, 0, 0);
    ledcAttachChannel(PIN_SPEAKER, 2000, 8, CH_SPEAKER);
    ledcWrite(PIN_SPEAKER, 0);
    analogSetPinAttenuation(PIN_LDR, ADC_0db);   // the LDR divider gives small voltages
    pinMode(PIN_LDR, INPUT);
}

void loop() {
    updateLed();
    updateSpeaker();
    updateLdr();
}

void beep(Beep b) {
    static const Note CLICK[] = {{3000, 12}};
    static const Note START[] = {{2000, 60}};
    static const Note TARGET[] = {{2400, 80}, {0, 60}, {2400, 80}};
    static const Note END[] = {{1600, 160}};
    static const Note READY[] = {{1500, 100}, {0, 40}, {2000, 100}, {0, 40}, {2600, 160}};
    static const Note SAVED[] = {{2200, 50}, {0, 30}, {2800, 60}};
    static const Note ERR[] = {{400, 250}};
    static const Note PRE[] = {{2600, 35}, {0, 90}, {2600, 35}};
    switch(b) {
        case B_CLICK: play(CLICK, 1, false); break;
        case B_START: play(START, 1, false); break;
        case B_TARGET: play(TARGET, 3, false); break;
        case B_END: play(END, 1, false); break;
        case B_READY: play(READY, 5, false); break;
        case B_SAVED: play(SAVED, 3, false); break;
        case B_ERROR: play(ERR, 1, false); break;
        case B_PRE: play(PRE, 3, false); break;
    }
}

void testBeep() {
    static const Note T[] = {{1500, 100}, {0, 40}, {2000, 100}, {0, 40}, {2600, 160}};
    play(T, 5, true);
}

int ldrRaw() { return ldrAvg < 0 ? 0 : (int)ldrAvg; }

float ambientFactor() {
    if(!Store::s.autoBright || ldrAvg < 0) return 1.0f;
    float span = ldrHi - ldrLo;
    if(span < 20) return 1.0f;           // not enough range seen yet
    float level = (ldrAvg - ldrLo) / span;    // 0 = lowest reading seen
    // Setting 1: a higher reading means darker. Setting 2: the other way round.
    float light = Store::s.autoBright == 1 ? 1.0f - level : level;
    return 0.15f + 0.85f * constrain(light, 0.0f, 1.0f);
}

}
