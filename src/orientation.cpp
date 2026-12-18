#include <orientation.h>
#include <settings.h>
#include <vibration.h>
#include <display.h>
#include <config.h>
#include <Arduino.h>
#include <math.h>

namespace {
    // Filtered gravity vector (m/s^2)
    float g[3] = {0, 0, 0};
    uint16_t nSamples = 0;

    // Candidate rotation waiting to be applied
    int16_t candidate = -1;
    unsigned long tCandidate = 0;

    float wrap180(float a) {
        while(a > 180.0f) a -= 360.0f;
        while(a <= -180.0f) a += 360.0f;
        return a;
    }

    uint16_t norm(int r) {
        r %= 360;
        if(r < 0) r += 360;
        return (uint16_t)r;
    }

    // Gravity angle in the IMU X/Y plane (the display plane), degrees.
    // Returns false if the board is too close to flat to tell.
    bool angleOf(const float v[3], float& angle) {
        float inPlane = sqrtf(v[0]*v[0] + v[1]*v[1]);
        if(inPlane < ORIENT_MIN_INPLANE) return false;
        angle = atan2f(v[1], v[0]) * 180.0f / (float)PI;
        return true;
    }

    // Rotation for a gravity angle. Without hysteresis this is the nearest
    // quarter turn; with it, a quarter turn other than 'current' is only
    // returned when the angle is within ORIENT_CAPTURE_DEG of its centre.
    int rotationForAngle(float angle, int current) {
        const DisplaySettings& d = Settings::display;
        float delta = wrap180(angle - d.refAngle);
        int steps = (int)lroundf(delta / 90.0f);
        float off = fabsf(delta - steps * 90.0f);
        int dir = (d.autoMode == 2) ? -1 : 1;
        int rot = norm((int)d.refRotation + dir * steps * 90);
        if(current >= 0 && rot != current && off > ORIENT_CAPTURE_DEG) return current;
        return rot;
    }
}

namespace Orientation {

uint16_t targetRotation() {
    const DisplaySettings& d = Settings::display;
    if(!d.autoMode) return d.rotation;
    if(!d.refValid) return d.refRotation;
    float angle;
    if(nSamples < ORIENT_MIN_SAMPLES || !angleOf(g, angle)) return Display::getRotation();
    return rotationForAngle(angle, Display::getRotation());
}

void begin() {
    nSamples = 0;
    candidate = -1;
    const DisplaySettings& d = Settings::display;
    if(!d.autoMode) {
        Display::setRotation(d.rotation);
        return;
    }
    Display::setRotation(d.refRotation);
    if(!d.refValid) return;

    // At boot the machine is normally quiet: take a quick reading so the
    // first screen is already the right way up.
    float sum[3] = {0, 0, 0};
    int n = 0;
    for(int i = 0; i < 5; i++) {
        if(Vibration::measure() > Settings::current.vibThresh * ORIENT_QUIET_FRACTION) continue;
        float m[3];
        Vibration::lastMean(m);
        for(int a = 0; a < 3; a++) sum[a] += m[a];
        n++;
    }
    if(n >= 3) {
        for(int a = 0; a < 3; a++) g[a] = sum[a] / n;
        nSamples = ORIENT_MIN_SAMPLES;
        float angle;
        if(angleOf(g, angle)) Display::setRotation(rotationForAngle(angle, -1));
    }
}

bool update(bool idle) {
    const DisplaySettings& d = Settings::display;

    // Manual rotation (or auto without calibration) changed over serial
    if(!d.autoMode || !d.refValid) {
        uint16_t want = d.autoMode ? d.refRotation : d.rotation;
        if(Display::getRotation() != want) {
            Display::setRotation(want);
            candidate = -1;
            return true;
        }
    }

    // Only quiet samples go into the filter, so pump vibration, knocking
    // out the puck or locking in the portafilter never move it.
    bool quiet = Vibration::lastLevel() <= Settings::current.vibThresh * ORIENT_QUIET_FRACTION;
    if(!idle || !quiet) {
        candidate = -1;
        return false;
    }

    float m[3];
    Vibration::lastMean(m);
    if(nSamples == 0) {
        for(int a = 0; a < 3; a++) g[a] = m[a];
    } else {
        for(int a = 0; a < 3; a++) g[a] += ORIENT_FILTER_ALPHA * (m[a] - g[a]);
    }
    if(nSamples < ORIENT_MIN_SAMPLES) nSamples++;

    if(!d.autoMode || !d.refValid || nSamples < ORIENT_MIN_SAMPLES) return false;

    float angle;
    if(!angleOf(g, angle)) {
        candidate = -1;
        return false;
    }

    int current = Display::getRotation();
    int rot = rotationForAngle(angle, current);
    if(rot == current) {
        candidate = -1;
        return false;
    }
    if(rot != candidate) {
        candidate = rot;
        tCandidate = millis();
        return false;
    }
    if(millis() - tCandidate < ORIENT_STABLE_MS) return false;

    Display::setRotation(rot);
    candidate = -1;
    return true;
}

bool calibrate(uint16_t rotationThatLooksRight) {
    float sum[3] = {0, 0, 0};
    const int n = 5;
    for(int i = 0; i < n; i++) {
        Vibration::measure();
        float m[3];
        Vibration::lastMean(m);
        for(int a = 0; a < 3; a++) sum[a] += m[a];
    }
    for(int a = 0; a < 3; a++) g[a] = sum[a] / n;
    nSamples = ORIENT_MIN_SAMPLES;
    candidate = -1;

    DisplaySettings& d = Settings::display;
    d.refRotation = norm(rotationThatLooksRight);
    float angle;
    if(!angleOf(g, angle)) {
        d.refValid = 0;
        return false;
    }
    d.refAngle = angle;
    d.refValid = 1;
    return true;
}

void print() {
    float angle = 0;
    bool ok = angleOf(g, angle);
    Serial.printf("gravity x %.2f  y %.2f  z %.2f  (m/s^2)\r\n", g[0], g[1], g[2]);
    if(ok) Serial.printf("angle %.0f deg in display plane\r\n", angle);
    else Serial.print("board is (nearly) flat: auto-orient holds the current rotation\r\n");
    Serial.printf("display rotation now %u, target %u\r\n", Display::getRotation(), targetRotation());
}

}
