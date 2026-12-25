#include "touch.h"
#include "config.h"
#include "settings.h"

namespace {
    // The XPT2046 is read by toggling the pins in software ("bit-bang"), so
    // the ESP32's second SPI unit is free for the microSD card. Same command
    // sequence and averaging as the PaulStoffregen library used before, so
    // saved touch calibrations stay valid.
    inline void clk(bool v) { digitalWrite(PIN_TOUCH_CLK, v); }

    uint16_t xfer(uint8_t cmd) {
        // send the 8-bit command, then clock in 16 bits of the answer
        for(int i = 7; i >= 0; i--) {
            digitalWrite(PIN_TOUCH_MOSI, (cmd >> i) & 1);
            delayMicroseconds(1);
            clk(1); delayMicroseconds(1); clk(0);
        }
        digitalWrite(PIN_TOUCH_MOSI, 0);
        uint16_t v = 0;
        for(int i = 0; i < 16; i++) {
            clk(1); delayMicroseconds(1);
            v = (v << 1) | digitalRead(PIN_TOUCH_MISO);
            clk(0); delayMicroseconds(1);
        }
        return (v >> 3) & 0x0FFF;
    }

    int16_t bestTwoAvg(int16_t x, int16_t y, int16_t z) {
        int16_t da = abs(x - y), db = abs(x - z), dc = abs(z - y);
        if(da <= db && da <= dc) return (x + y) >> 1;
        if(db <= da && db <= dc) return (x + z) >> 1;
        return (y + z) >> 1;
    }

    // one reading: pressure, then x/y three times each (x = 0x91, y = 0xD1)
    bool readRaw(int& x, int& y, int& z) {
        digitalWrite(PIN_TOUCH_CS, LOW);
        int z1 = xfer(0xB1);
        int z2 = xfer(0xC1);
        z = z1 + 4095 - z2;
        if(z < 400) {
            xfer(0xD0);                  // power down, pen interrupt on
            digitalWrite(PIN_TOUCH_CS, HIGH);
            return false;
        }
        xfer(0x91);                      // first X is always noisy
        int16_t d[6];
        d[0] = xfer(0x91); d[1] = xfer(0xD1);
        d[2] = xfer(0x91); d[3] = xfer(0xD1);
        d[4] = xfer(0x91); d[5] = xfer(0xD0);
        digitalWrite(PIN_TOUCH_CS, HIGH);
        x = bestTwoAvg(d[0], d[2], d[4]);
        y = bestTwoAvg(d[1], d[3], d[5]);
        return true;
    }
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
    pinMode(PIN_TOUCH_CS, OUTPUT);
    digitalWrite(PIN_TOUCH_CS, HIGH);
    pinMode(PIN_TOUCH_CLK, OUTPUT);
    digitalWrite(PIN_TOUCH_CLK, LOW);
    pinMode(PIN_TOUCH_MOSI, OUTPUT);
    pinMode(PIN_TOUCH_MISO, INPUT);
    pinMode(PIN_TOUCH_IRQ, INPUT);
    if(Store::s.touchCalOk) memcpy(cal, Store::s.touchCal, sizeof(cal));
    else useDefaultCalibration();
    rot = Store::s.rotation & 1;
}

void useDefaultCalibration() { memcpy(cal, DEF_CAL, sizeof(cal)); }

void setRotation(uint8_t r) { rot = r & 1; }

bool raw(int& rx, int& ry) {
    // pen interrupt line is low while the screen is pressed: skip the
    // SPI reads when nobody is touching it
    if(digitalRead(PIN_TOUCH_IRQ) == HIGH) return false;
    int z;
    return readRaw(rx, ry, z);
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
        } else if(dragging) {
            int dx = lastX - startX, ady = abs(lastY - startY);
            if(abs(dx) > 60 && abs(dx) > 2 * ady) {
                info.ev = SWIPE; info.x = startX; info.y = startY; info.dy = dx;
            }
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
