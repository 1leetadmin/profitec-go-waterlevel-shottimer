#include "touch.h"
#include "config.h"
#include "settings.h"
#include <SPI.h>
#include <XPT2046_Touchscreen.h>

namespace {
    SPIClass touchSpi(VSPI);
    XPT2046_Touchscreen ts(PIN_TOUCH_CS, PIN_TOUCH_IRQ);
    const int W = 320, H = 240;
    uint8_t rot = 0;

    // Default mapping for the CYD (raw values with the library's rotation 1),
    // used until the screen is calibrated: x 200..3700 -> 0..320,
    // y 240..3800 -> 0..240. Calibrate from Setup if taps land off target.
    const float DEF_CAL[6] = {320.0f / 3500.0f, 0, -200.0f * 320.0f / 3500.0f,
                              0, 240.0f / 3560.0f, -240.0f * 240.0f / 3560.0f};
    float cal[6];

    bool isDown = false;
    uint32_t downAt = 0, lastSeen = 0, activity = 0;
    int startX = 0, startY = 0, lastX = 0, lastY = 0, dragRefY = 0;
    bool dragging = false, longSent = false;

    // landscape (rotation 0) coordinates -> current rotation
    void toScreen(float lx, float ly, int& x, int& y) {
        int ix = (int)lx, iy = (int)ly;
        if(rot == 1) { ix = W - 1 - ix; iy = H - 1 - iy; }
        x = constrain(ix, 0, W - 1);
        y = constrain(iy, 0, H - 1);
    }

    bool readScreen(int& x, int& y) {
        int rx, ry;
        if(!Touch::raw(rx, ry)) return false;
        float lx = cal[0] * rx + cal[1] * ry + cal[2];
        float ly = cal[3] * rx + cal[4] * ry + cal[5];
        toScreen(lx, ly, x, y);
        return true;
    }
}

namespace Touch {

void begin() {
    touchSpi.begin(PIN_TOUCH_CLK, PIN_TOUCH_MISO, PIN_TOUCH_MOSI, PIN_TOUCH_CS);
    ts.begin(touchSpi);
    ts.setRotation(1);
    if(Store::s.touchCalOk) memcpy(cal, Store::s.touchCal, sizeof(cal));
    else useDefaultCalibration();
    rot = Store::s.rotation & 1;
}

void useDefaultCalibration() { memcpy(cal, DEF_CAL, sizeof(cal)); }

void setRotation(uint8_t r) { rot = r & 1; }

bool raw(int& rx, int& ry) {
    if(!ts.touched()) return false;
    TS_Point p = ts.getPoint();
    if(p.z < 250) return false;
    rx = p.x;
    ry = p.y;
    return true;
}

bool solveCalibration(const int sx[3], const int sy[3], const int rx[3], const int ry[3]) {
    // screen points (current rotation) -> landscape frame
    float lx[3], ly[3];
    for(int i = 0; i < 3; i++) {
        lx[i] = rot == 1 ? W - 1 - sx[i] : sx[i];
        ly[i] = rot == 1 ? H - 1 - sy[i] : sy[i];
    }
    // Solve [rx ry 1] * [a b c]^T = lx (and the same for ly) by Cramer's rule
    float det = (float)rx[0] * (ry[1] - ry[2]) - (float)ry[0] * (rx[1] - rx[2]) +
                ((float)rx[1] * ry[2] - (float)rx[2] * ry[1]);
    if(fabsf(det) < 1000.0f) return false;      // points in a line or no touch
    auto solve = [&](const float* t, float* out) {
        out[0] = (t[0] * (ry[1] - ry[2]) - ry[0] * (t[1] - t[2]) + (t[1] * ry[2] - t[2] * ry[1])) / det;
        out[1] = (rx[0] * (t[1] - t[2]) - t[0] * (rx[1] - rx[2]) + (rx[1] * t[2] - rx[2] * t[1])) / det;
        out[2] = (rx[0] * (ry[1] * t[2] - ry[2] * t[1]) - ry[0] * (rx[1] * t[2] - rx[2] * t[1]) +
                  t[0] * (rx[1] * ry[2] - rx[2] * ry[1])) / det;
    };
    float c[6];
    solve(lx, c);
    solve(ly, c + 3);
    memcpy(cal, c, sizeof(cal));
    memcpy(Store::s.touchCal, c, sizeof(c));
    Store::s.touchCalOk = 1;
    return true;
}

Info poll() {
    Info info = {NONE, 0, 0, 0};
    int x, y;
    uint32_t now = millis();
    bool touching = readScreen(x, y);
    if(touching) {
        lastSeen = now;
        activity = now;
        if(!isDown) {
            isDown = true;
            downAt = now;
            startX = lastX = x;
            startY = lastY = y;
            dragRefY = y;
            dragging = false;
            longSent = false;
            info.ev = DOWN; info.x = x; info.y = y;
            return info;
        }
        // light smoothing: resistive panels jitter
        lastX = (lastX + x) / 2;
        lastY = (lastY + y) / 2;
        if(!dragging && (abs(lastX - startX) > TOUCH_MOVE_PX || abs(lastY - startY) > TOUCH_MOVE_PX)) {
            dragging = true;
            dragRefY = lastY;
        }
        if(dragging && lastY != dragRefY) {
            info.ev = DRAG; info.x = lastX; info.y = lastY;
            info.dy = lastY - dragRefY;
            dragRefY = lastY;
            return info;
        }
        if(!dragging && !longSent && now - downAt >= TOUCH_LONG_MS) {
            longSent = true;
            info.ev = LONG; info.x = startX; info.y = startY;
            return info;
        }
        return info;
    }
    // released? (allow short dropouts while the finger is down)
    if(isDown && now - lastSeen > 40) {
        isDown = false;
        if(!dragging && !longSent) {
            info.ev = TAP; info.x = startX; info.y = startY;
        }
    }
    return info;
}

bool down() { return isDown; }
int curX() { return lastX; }
int curY() { return lastY; }
uint32_t heldMs() { return isDown ? millis() - downAt : 0; }
uint32_t lastActivity() { return activity; }

}
