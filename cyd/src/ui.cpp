// CYD user interface: 320x240 landscape, touch only.
// Bottom tab bar: Home, Stats, Log, Service, Wi-Fi, Setup. During a shot the
// whole screen shows the timer. UNTESTED ON HARDWARE.
#include "ui.h"
#include "config.h"
#include "settings.h"
#include "shot.h"
#include "imu.h"
#include "touch.h"
#include "extras.h"
#include "net.h"
#include <TFT_eSPI.h>
#include <time.h>
#include "../../include/logo.h"

namespace {
    TFT_eSPI tft;
    TFT_eSprite spr(&tft);
    const int W = 320, H = 240;
    bool sprOk = false;

    // ---------- panel variants ----------
    const char* PANEL_NAMES[] = {"ILI9341", "ST7789", "ST7789 alt"};
    const int NUM_PANELS = 3;

    // ---------- themes ----------
    const char* THEME_NAMES[] = {"Classic", "Zones", "Digits", "Night", "Mono"};
    const int NUM_THEMES = 5;

    uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) {
        return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
    }

    struct Palette {
        uint16_t bg, fg, dim, accent, green, orange, red, track, button, ink;
    };

    Palette pal() {
        Palette p;
        p.bg = rgb(0, 0, 0);
        p.fg = rgb(255, 255, 255);
        p.dim = rgb(140, 140, 140);
        p.accent = rgb(0, 200, 255);
        p.green = rgb(0, 220, 80);
        p.orange = rgb(255, 150, 0);
        p.red = rgb(255, 40, 40);
        p.track = rgb(45, 45, 45);
        p.button = rgb(60, 60, 70);
        p.ink = rgb(0, 0, 0);
        switch(Store::s.theme) {
            case 3: // Night: everything dark red
                p.fg = rgb(200, 30, 20); p.dim = rgb(110, 20, 10);
                p.accent = p.green = p.orange = p.red = rgb(200, 30, 20);
                p.track = rgb(40, 5, 0); p.button = rgb(60, 10, 5);
                break;
            case 4: // Mono
                p.accent = p.green = p.orange = p.red = rgb(255, 255, 255);
                break;
        }
        return p;
    }

    uint16_t zoneIdxColor(const Palette& p, int z) {
        return z == 0 ? p.green : z == 1 ? p.orange : p.red;
    }

    // running shot: progress zones
    uint16_t zoneColor(const Palette& p, float t) {
        if(Store::s.theme == 0) return p.accent;   // Classic: one colour
        return zoneIdxColor(p, Store::zoneOf(t));
    }

    // finished shot: how close to the target it was
    uint16_t resultColor(const Palette& p, float t) {
        if(Store::s.theme == 0) return p.accent;
        return zoneIdxColor(p, Store::resultZoneOf(t));
    }

    // ---------- geometry ----------
    struct Rect {
        int x, y, w, h;
        bool hit(int px, int py) const { return px >= x && px < x + w && py >= y && py < y + h; }
    };
    const int TAB_Y = 204, TAB_H = H - TAB_Y;
    const int CONTENT_H = TAB_Y;

    // ---------- pages and modes ----------
    enum Page { HOME, STATS, HISTORY, SERVICE, WIFI, SETUP, NUM_PAGES };
    const char* TAB_NAMES[] = {"Home", "Stats", "Log", "Service", "Wi-Fi", "Setup"};
    enum Mode { M_PAGE, M_EDIT, M_CALIB, M_TOUCHCAL };
    Page page = HOME;
    Mode mode = M_PAGE;
    int histTop = 0, histSel = 0;
    float histScroll = 0;
    int menuTop = 0, menuIdx = 0;
    float menuScroll = 0;
    bool setupDirty = false;
    uint32_t setupActivity = 0;
    int confirmService = -1;
    uint32_t confirmUntil = 0;
    uint32_t toastUntil = 0;
    char toast[48] = "";
    uint32_t bootMs = 0;
    bool readyNotified = false;
    bool swallowTouch = false;     // the touch that woke the screen does nothing else

    // backlight
    bool isAsleep = false;
    uint32_t lastWake = 0;
    int curDuty = -1;

    // alert flash
    bool alertInv = false;
    uint32_t alertToggle = 0;

    // shot beeps
    Shot::State prevState = Shot::IDLE;
    bool targetBeeped = false;

    // +/- auto repeat
    int repeatDir = 0;
    uint32_t repeatNext = 0;

    void showToast(const char* msg, uint32_t ms = 2000) {
        strlcpy(toast, msg, sizeof(toast));
        toastUntil = millis() + ms;
    }

    // ---------- auto-calibration (vibration) ----------
    struct Calib {
        int phase;          // 0 quiet, 1 wait pump, 2 measure pump, 3 result, 4 failed
        uint32_t phaseStart;
        uint32_t seq;
        float noiseMax, noiseSum; int noiseN;
        float pumpSum, ratioSum; int pumpN;
        float newThresh, newRatio;
    } cal;

    void calibStart() {
        memset(&cal, 0, sizeof(cal));
        cal.phaseStart = millis();
        mode = M_CALIB;
    }

    void calibStep() {
        VibWindow w;
        if(!Imu::latest(w, cal.seq)) return;
        uint32_t t = millis() - cal.phaseStart;
        switch(cal.phase) {
            case 0:
                if(t > 1000) {   // let hands settle after the tap
                    cal.noiseSum += w.level; cal.noiseN++;
                    if(w.level > cal.noiseMax) cal.noiseMax = w.level;
                }
                if(t > 6000) { cal.phase = 1; cal.phaseStart = millis(); }
                break;
            case 1: {
                float trigger = max(cal.noiseMax * 3.0f, 0.03f);
                if(w.level > trigger) { cal.phase = 2; cal.phaseStart = millis(); }
                else if(t > 30000) { cal.phase = 4; Extras::beep(Extras::B_ERROR); }
                break;
            }
            case 2:
                if(t > 500) {
                    cal.pumpSum += w.level; cal.ratioSum += w.pumpRatio; cal.pumpN++;
                }
                if(t > 4500) {
                    float pump = cal.pumpN ? cal.pumpSum / cal.pumpN : 0;
                    float noise = cal.noiseMax;
                    float th = noise + 0.3f * (pump - noise);
                    if(th < noise * 1.5f) th = noise * 1.5f;
                    if(th < 0.02f) th = 0.02f;
                    cal.newThresh = th;
                    float ratio = cal.pumpN ? cal.ratioSum / cal.pumpN : 0;
                    cal.newRatio = constrain(ratio * 0.5f, 0.05f, 0.9f);
                    cal.phase = pump > noise * 2.0f ? 3 : 4;
                    Extras::beep(cal.phase == 3 ? Extras::B_SAVED : Extras::B_ERROR);
                }
                break;
        }
    }

    // ---------- touch calibration ----------
    const int TC_X[3] = {24, W - 24, 24};
    const int TC_Y[3] = {24, 24, H - 24};
    int tcStep = 0;
    int tcRx[3], tcRy[3];
    bool tcWaitRelease = false;
    uint32_t tcReleasedAt = 0;

    // ---------- settings list ----------
    enum ItemType { T_FLOAT, T_U8, T_U16, T_ENUM, T_ACTION };
    enum Action { A_NONE, A_CALIB, A_TOUCHCAL, A_WIFI, A_BEEP, A_RESTART };
    struct Item {
        const char* name;
        ItemType type;
        void* ptr;
        float minV, maxV, step;
        const char* const* labels;
        int nLabels;
        Action action;
        const char* unit;
    };

    const char* OFFON[] = {"Off", "On"};
    const char* ZONE_NAMES[] = {"Around target", "Fixed"};
    const char* ROT_NAMES[] = {"Normal", "Upside down"};
    const char* BEEP_NAMES[] = {"Off", "Quiet", "Loud"};
    const char* AUTOB_NAMES[] = {"Off", "On", "On (rev)"};
    const char* presetNames[NUM_PRESETS];

    Item items[] = {
        {"Auto-calibrate", T_ACTION, nullptr, 0, 0, 0, nullptr, 0, A_CALIB, ""},
        {"Threshold", T_FLOAT, &Store::s.vibThresh, 0.02f, 20.0f, 0, nullptr, 0, A_NONE, ""},
        {"Pump filter", T_ENUM, &Store::s.pumpFilter, 0, 1, 1, OFFON, 2, A_NONE, ""},
        {"Filter min", T_FLOAT, &Store::s.pumpRatioMin, 0.05f, 0.9f, 0.05f, nullptr, 0, A_NONE, ""},
        {"Start delay", T_U16, &Store::s.startDebounceMs, 0, 5000, 250, nullptr, 0, A_NONE, " ms"},
        {"Stop delay", T_U16, &Store::s.stopDelayMs, 250, 5000, 250, nullptr, 0, A_NONE, " ms"},
        {"Flush under", T_U8, &Store::s.flushUnderS, 0, 30, 1, nullptr, 0, A_NONE, " s"},
        {"Alert at", T_U8, &Store::s.alertS, 0, 60, 1, nullptr, 0, A_NONE, " s"},
        {"Refill over", T_U8, &Store::s.maxShotS, 0, 120, 5, nullptr, 0, A_NONE, " s"},
        {"Learn refills", T_ENUM, &Store::s.learnRefill, 0, 1, 1, OFFON, 2, A_NONE, ""},
        {"Recipe", T_ENUM, &Store::s.preset, 0, NUM_PRESETS - 1, 1, presetNames, NUM_PRESETS, A_NONE, ""},
        {"Target time", T_U8, nullptr, 10, 60, 1, nullptr, 0, A_NONE, " s"},
        {"Green until", T_U8, nullptr, 0, 60, 1, nullptr, 0, A_NONE, " s"},
        {"Orange until", T_U8, nullptr, 0, 60, 1, nullptr, 0, A_NONE, " s"},
        {"Zone style", T_ENUM, &Store::s.zoneStyle, 0, 1, 1, ZONE_NAMES, 2, A_NONE, ""},
        {"Zone window", T_U8, &Store::s.zoneWindowS, 1, 10, 1, nullptr, 0, A_NONE, " s"},
        {"Theme", T_ENUM, &Store::s.theme, 0, NUM_THEMES - 1, 1, THEME_NAMES, NUM_THEMES, A_NONE, ""},
        {"Beeps", T_ENUM, &Store::s.beep, 0, 2, 1, BEEP_NAMES, 3, A_NONE, ""},
        {"Test beep", T_ACTION, nullptr, 0, 0, 0, nullptr, 0, A_BEEP, ""},
        {"Status LED", T_ENUM, &Store::s.led, 0, 1, 1, OFFON, 2, A_NONE, ""},
        {"LED brightness", T_U8, &Store::s.ledBright, 5, 100, 5, nullptr, 0, A_NONE, " %"},
        {"Brightness", T_U8, &Store::s.brightness, 5, 100, 5, nullptr, 0, A_NONE, " %"},
        {"Auto bright", T_ENUM, &Store::s.autoBright, 0, 2, 1, AUTOB_NAMES, 3, A_NONE, ""},
        {"Night dim", T_U8, &Store::s.nightDim, 0, 100, 5, nullptr, 0, A_NONE, " %"},
        {"Night from", T_U8, &Store::s.nightFrom, 0, 23, 1, nullptr, 0, A_NONE, " h"},
        {"Night to", T_U8, &Store::s.nightTo, 0, 23, 1, nullptr, 0, A_NONE, " h"},
        {"Sleep after", T_U8, &Store::s.sleepMin, 0, 60, 1, nullptr, 0, A_NONE, " min"},
        {"Rotation", T_ENUM, &Store::s.rotation, 0, 1, 1, ROT_NAMES, 2, A_NONE, ""},
        {"Panel", T_ENUM, &Store::s.panel, 0, NUM_PANELS - 1, 1, PANEL_NAMES, NUM_PANELS, A_NONE, ""},
        {"Invert colours", T_ENUM, &Store::s.invert, 0, 1, 1, OFFON, 2, A_NONE, ""},
        {"Swap red/blue", T_ENUM, &Store::s.swapRB, 0, 1, 1, OFFON, 2, A_NONE, ""},
        {"Touch calibrate", T_ACTION, nullptr, 0, 0, 0, nullptr, 0, A_TOUCHCAL, ""},
        {"Boot logo", T_ENUM, &Store::s.splash, 0, 1, 1, OFFON, 2, A_NONE, ""},
        {"Warm-up", T_U8, &Store::s.warmupMin, 0, 60, 1, nullptr, 0, A_NONE, " min"},
        {"Backflush every", T_U16, &Store::s.backflushEvery, 0, 300, 5, nullptr, 0, A_NONE, ""},
        {"Descale days", T_U16, &Store::s.descaleDays, 0, 365, 5, nullptr, 0, A_NONE, ""},
        {"Gasket days", T_U16, &Store::s.gasketDays, 0, 730, 30, nullptr, 0, A_NONE, ""},
        {"Pump Hz", T_U8, &Store::s.pumpHz, 50, 60, 10, nullptr, 0, A_NONE, " Hz"},
        {"Wi-Fi setup", T_ACTION, nullptr, 0, 0, 0, nullptr, 0, A_WIFI, ""},
        {"Restart", T_ACTION, nullptr, 0, 0, 0, nullptr, 0, A_RESTART, ""},
    };
    const int NUM_ITEMS = sizeof(items) / sizeof(items[0]);
    int IDX_TARGET = -1, IDX_GREEN = -1, IDX_ORANGE = -1;

    int itemIndex(const char* name) {
        for(int i = 0; i < NUM_ITEMS; i++) if(!strcmp(items[i].name, name)) return i;
        return -1;
    }

    void refreshPresetItems() {
        if(IDX_TARGET < 0) {
            IDX_TARGET = itemIndex("Target time");
            IDX_GREEN = itemIndex("Green until");
            IDX_ORANGE = itemIndex("Orange until");
        }
        for(int i = 0; i < NUM_PRESETS; i++) presetNames[i] = Store::s.presets[i].name;
        Preset& p = Store::s.presets[Store::s.preset < NUM_PRESETS ? Store::s.preset : 0];
        items[IDX_TARGET].ptr = &p.targetS;
        items[IDX_GREEN].ptr = &p.greenEndS;
        items[IDX_ORANGE].ptr = &p.orangeEndS;
    }

    float itemGet(const Item& it) {
        switch(it.type) {
            case T_FLOAT: return *(float*)it.ptr;
            case T_U8: case T_ENUM: return *(uint8_t*)it.ptr;
            case T_U16: return *(uint16_t*)it.ptr;
            default: return 0;
        }
    }

    void itemSet(const Item& it, float v) {
        v = constrain(v, it.minV, it.maxV);
        switch(it.type) {
            case T_FLOAT: *(float*)it.ptr = v; break;
            case T_U8: case T_ENUM: *(uint8_t*)it.ptr = (uint8_t)lroundf(v); break;
            case T_U16: *(uint16_t*)it.ptr = (uint16_t)lroundf(v); break;
            default: break;
        }
    }

    float thresholdStep(float v, int dir) {
        float probe = dir > 0 ? v : v - 0.001f;
        if(probe < 0.5f) return 0.01f;
        if(probe < 2.0f) return 0.05f;
        return 0.1f;
    }

    String itemText(const Item& it) {
        char b[24];
        switch(it.type) {
            case T_ACTION: return ">";
            case T_ENUM: {
                int v = (int)itemGet(it);
                return (v >= 0 && v < it.nLabels) ? String(it.labels[v]) : String(v);
            }
            case T_FLOAT:
                snprintf(b, sizeof(b), "%.2f", itemGet(it));
                return b;
            default:
                if(it.ptr == &Store::s.alertS && Store::s.alertS == 0) return "Off";
                if(it.ptr == &Store::s.maxShotS && Store::s.maxShotS == 0) return "Off";
                if(it.ptr == &Store::s.sleepMin && Store::s.sleepMin == 0) return "Never";
                if(it.ptr == &Store::s.warmupMin && Store::s.warmupMin == 0) return "Off";
                if((it.ptr == &Store::s.backflushEvery || it.ptr == &Store::s.descaleDays ||
                    it.ptr == &Store::s.gasketDays) && itemGet(it) == 0) return "Off";
                snprintf(b, sizeof(b), "%d%s", (int)itemGet(it), it.unit);
                return b;
        }
    }

    // ---------- display helpers ----------
    bool inverted() {
        bool base = Store::s.panel >= 1;          // ST7789 panels want inversion on
        return base ^ (Store::s.invert != 0);
    }

    void st7789Init() {
        // ST7789 start-up sequence (from TFT_eSPI's ST7789 driver)
        tft.writecommand(0x01); delay(150);           // software reset
        tft.writecommand(0x11); delay(120);           // sleep out
        tft.writecommand(0x13);                       // normal mode
        tft.writecommand(0xB6); tft.writedata(0x0A); tft.writedata(0x82);
        tft.writecommand(0xB0); tft.writedata(0x00); tft.writedata(0xE0);
        tft.writecommand(0x3A); tft.writedata(0x55); delay(10);
        tft.writecommand(0xB2);
        const uint8_t por[] = {0x0C, 0x0C, 0x00, 0x33, 0x33};
        for(uint8_t v : por) tft.writedata(v);
        tft.writecommand(0xB7); tft.writedata(0x35);
        tft.writecommand(0xBB); tft.writedata(0x28);
        tft.writecommand(0xC0); tft.writedata(0x0C);
        tft.writecommand(0xC2); tft.writedata(0x01); tft.writedata(0xFF);
        tft.writecommand(0xC3); tft.writedata(0x10);
        tft.writecommand(0xC4); tft.writedata(0x20);
        tft.writecommand(0xC6); tft.writedata(0x0F);
        tft.writecommand(0xD0); tft.writedata(0xA4); tft.writedata(0xA1);
        const uint8_t pg[] = {0xD0, 0x00, 0x02, 0x07, 0x0A, 0x28, 0x32, 0x44, 0x42, 0x06, 0x0E, 0x12, 0x14, 0x17};
        const uint8_t ng[] = {0xD0, 0x00, 0x02, 0x07, 0x0A, 0x28, 0x31, 0x54, 0x47, 0x0E, 0x1C, 0x17, 0x1B, 0x1E};
        tft.writecommand(0xE0); for(uint8_t v : pg) tft.writedata(v);
        tft.writecommand(0xE1); for(uint8_t v : ng) tft.writedata(v);
        tft.writecommand(0x29); delay(50);            // display on
    }

    void applyMadctl() {
        // Landscape: rotation 1 = MV, rotation 3 = MX|MY|MV. Bit 3 = BGR order;
        // the CYD panels (both kinds) are wired BGR, "Swap red/blue" flips it.
        uint8_t m = (Store::s.rotation & 1) ? 0xE0 : 0x20;
        if(!Store::s.swapRB) m |= 0x08;
        tft.writecommand(0x36);
        tft.writedata(m);
    }

    void setupPanel() {
        tft.init();
        if(Store::s.panel == 2) st7789Init();
        tft.setRotation((Store::s.rotation & 1) ? 3 : 1);
        applyMadctl();
        tft.invertDisplay(inverted());
        tft.fillScreen(TFT_BLACK);
        Touch::setRotation(Store::s.rotation & 1);
        if(!sprOk) {
            // A 16-bit full-screen buffer (150 KB) doesn't fit next to Wi-Fi on
            // an ESP32 without PSRAM; 8-bit colour (75 KB) does.
            spr.setColorDepth(8);
            sprOk = spr.createSprite(W, H) != nullptr;
            if(!sprOk) Serial.println("Screen buffer: out of memory");
        }
    }

    bool isNight() {
        if(!Net::timeValid()) return false;
        time_t now = time(nullptr);
        struct tm t;
        localtime_r(&now, &t);
        int h = t.tm_hour;
        uint8_t a = Store::s.nightFrom, b = Store::s.nightTo;
        if(a == b) return false;
        return a < b ? (h >= a && h < b) : (h >= a || h < b);
    }

    void setBacklight(int pct) {
        int duty = constrain(pct, 0, 100) * 255 / 100;
        if(duty != curDuty) {
            ledcWrite(PIN_TFT_BL, duty);
            curDuty = duty;
        }
    }

    void updateBacklight() {
        Shot::State s = Shot::state();
        bool busy = s == Shot::RUNNING || s == Shot::ARMING || s == Shot::RESULT || mode == M_CALIB ||
                    mode == M_TOUCHCAL || mode == M_EDIT;
        uint32_t idleFor = millis() - lastWake;
        if(!busy && Store::s.sleepMin > 0 && idleFor > (uint32_t)Store::s.sleepMin * 60000UL) {
            isAsleep = true;
        }
        if(busy) isAsleep = false;
        float pct = isNight() && !busy ? Store::s.nightDim : Store::s.brightness;
        pct *= Extras::ambientFactor();
        if(isAsleep) pct = 0;
        else if(pct < 3) pct = 3;   // never fully dark while awake
        setBacklight((int)pct);
    }

    // ---------- drawing helpers ----------
    void button(const Rect& r, const char* label, uint16_t bg, uint16_t fg, int font = 2) {
        spr.fillRoundRect(r.x, r.y, r.w, r.h, 6, bg);
        spr.setTextDatum(MC_DATUM);
        spr.setTextColor(fg, bg);
        spr.drawString(label, r.x + r.w / 2, r.y + r.h / 2 + 1, font);
    }

    void arrowUp(const Rect& r, uint16_t bg, uint16_t fg) {
        spr.fillRoundRect(r.x, r.y, r.w, r.h, 6, bg);
        int cx = r.x + r.w / 2, cy = r.y + r.h / 2;
        spr.fillTriangle(cx - 12, cy + 7, cx + 12, cy + 7, cx, cy - 9, fg);
    }

    void arrowDown(const Rect& r, uint16_t bg, uint16_t fg) {
        spr.fillRoundRect(r.x, r.y, r.w, r.h, 6, bg);
        int cx = r.x + r.w / 2, cy = r.y + r.h / 2;
        spr.fillTriangle(cx - 12, cy - 7, cx + 12, cy - 7, cx, cy + 9, fg);
    }

    void drawRing(int cx, int cy, int r, int w, float frac, uint16_t col, const Palette& p) {
        spr.drawSmoothArc(cx, cy, r, r - w, 0, 360, p.track, p.bg, false);
        if(frac <= 0) return;
        if(frac > 1) frac = 1;
        uint32_t span = (uint32_t)(frac * 360.0f);
        if(span < 2) return;
        // 0 degrees = 6 o'clock in TFT_eSPI; start at 12 o'clock (180)
        uint32_t end = 180 + span;
        if(end <= 360) {
            spr.drawSmoothArc(cx, cy, r, r - w, 180, end, col, p.bg, false);
        } else {
            spr.drawSmoothArc(cx, cy, r, r - w, 180, 360, col, p.bg, false);
            spr.drawSmoothArc(cx, cy, r, r - w, 0, end - 360, col, p.bg, false);
        }
    }

    void drawGraph(int x, int y, int w, int h, const Palette& p) {
        spr.drawRect(x, y, w, h, p.track);
        int n = Shot::traceLen();
        const uint8_t* tr = Shot::trace();
        // threshold line at 1/4 of full scale (scale = 4x threshold)
        int ty = y + h - 1 - (h - 2) / 4;
        for(int xx = x + 1; xx < x + w - 1; xx += 3) spr.drawPixel(xx, ty, p.dim);
        if(n < 2) return;
        int cols = w - 2;
        for(int i = 0; i < cols; i++) {
            int idx = n <= cols ? i : (int)((long)i * n / cols);
            if(n <= cols && i >= n) break;
            int v = tr[idx] * (h - 2) / 255;
            spr.drawFastVLine(x + 1 + i, y + h - 1 - v, v, p.accent);
        }
    }

    String fmtAgo(uint32_t s) {
        char b[24];
        if(s < 60) snprintf(b, sizeof(b), "%lus ago", (unsigned long)s);
        else if(s < 3600) snprintf(b, sizeof(b), "%lu min ago", (unsigned long)(s / 60));
        else if(s < 86400) snprintf(b, sizeof(b), "%luh %02lum ago", (unsigned long)(s / 3600), (unsigned long)((s / 60) % 60));
        else snprintf(b, sizeof(b), "%lu days ago", (unsigned long)(s / 86400));
        return b;
    }

    bool lastRealShot(ShotRecord& out) {
        for(int i = 0; i < Shot::historyCount(); i++) {
            if(Shot::history(i, out) && !out.flush) return true;
        }
        return false;
    }

    long lastShotAgo(const ShotRecord& r) {
        if(r.epoch && Net::timeValid()) return (long)(time(nullptr) - (time_t)r.epoch);
        if(Shot::lastShotEndMs()) return (millis() - Shot::lastShotEndMs()) / 1000;
        return -1;
    }

    void drawHeader(const char* title, const Palette& p) {
        spr.setTextDatum(TL_DATUM);
        spr.setTextColor(p.accent, p.bg);
        spr.drawString(title, 8, 4, 4);
        spr.setTextDatum(TR_DATUM);
        if(Net::timeValid()) {
            char b[8];
            time_t now = time(nullptr);
            struct tm t;
            localtime_r(&now, &t);
            strftime(b, sizeof(b), "%H:%M", &t);
            spr.setTextColor(p.dim, p.bg);
            spr.drawString(b, W - 8, 8, 2);
        }
        spr.drawFastHLine(0, 30, W, p.track);
    }

    void drawTabs(const Palette& p) {
        spr.fillRect(0, TAB_Y, W, TAB_H, p.track);
        int tw = W / NUM_PAGES;
        for(int i = 0; i < NUM_PAGES; i++) {
            int x = i * tw;
            bool on = i == page;
            if(on) spr.fillRect(x, TAB_Y, tw, TAB_H, p.button);
            if(on) spr.fillRect(x, TAB_Y, tw, 3, p.accent);
            spr.setTextDatum(MC_DATUM);
            spr.setTextColor(on ? p.fg : p.dim, on ? p.button : p.track);
            spr.drawString(TAB_NAMES[i], x + tw / 2, TAB_Y + TAB_H / 2 + 1, 2);
            // a dot on Service when something is due
            if(i == SERVICE && Shot::dueCount()) spr.fillCircle(x + tw - 7, TAB_Y + 9, 3, p.orange);
        }
    }

    // ---------- shot screen ----------
    Rect R_RES_KIND = {236, 168, 80, 32};
    Rect R_RES_DEL = {236, 204, 80, 32};
    int confirmDelete = -1;          // record index waiting for a second tap
    void drawShot(const Palette& p) {
        Shot::State s = Shot::state();
        float t = Shot::elapsedS();
        const Preset& pr = Store::preset();
        uint16_t col = s == Shot::RESULT ? resultColor(p, t) : zoneColor(p, t);
        const int cx = 114, cy = 120, r = 112;
        float frac = pr.targetS ? t / pr.targetS : 0;

        if(Store::s.theme == 2) {
            // Digits theme: no ring, huge coloured number, bar underneath
            spr.fillRect(8, 214, 212, 10, p.track);
            spr.fillRect(8, 214, (int)(212 * constrain(frac, 0.0f, 1.0f)), 10, col);
        } else {
            drawRing(cx, cy, r, 16, frac, col, p);
        }

        char b[24];
        int whole = (int)t;
        snprintf(b, sizeof(b), "%d", whole);
        spr.setTextDatum(MC_DATUM);
        spr.setTextColor(Store::s.theme == 2 ? col : p.fg, p.bg);
        spr.setTextSize(2);
        spr.drawString(b, cx, cy - 8, 7);       // 7-segment digits, ~96 px tall
        spr.setTextSize(1);
        snprintf(b, sizeof(b), ".%d s", (int)((t - whole) * 10) % 10);
        spr.setTextColor(p.dim, p.bg);
        spr.drawString(b, cx, cy + 56, 4);

        // right-hand panel
        const int ix = 236, iw = W - ix - 4;
        spr.setTextDatum(TL_DATUM);
        spr.setTextColor(p.fg, p.bg);
        spr.drawString(pr.name, ix, 6, 2);
        spr.setTextColor(p.dim, p.bg);
        snprintf(b, sizeof(b), "%.0fg > %.0fg", pr.doseDg / 10.0f, pr.yieldDg / 10.0f);
        spr.drawString(b, ix, 24, 2);
        snprintf(b, sizeof(b), "target %ds", pr.targetS);
        spr.drawString(b, ix, 42, 2);
        if(s == Shot::RESULT) {
            const ShotRecord* last = Shot::last();
            if(Shot::lastWasFlush()) {
                spr.setTextColor(p.dim, p.bg);
                spr.drawString(Shot::lastKind(), ix, 70, 2);
            } else if(last) {
                spr.setTextColor(p.dim, p.bg);
                spr.drawString("Score", ix, 66, 2);
                spr.setTextColor(p.fg, p.bg);
                snprintf(b, sizeof(b), "%d", last->score);
                spr.drawString(b, ix, 82, 4);
                spr.setTextColor(p.dim, p.bg);
                snprintf(b, sizeof(b), "steady %d%%", last->steadiness);
                spr.drawString(b, ix, 110, 2);
            }
            drawGraph(ix, 130, iw, 34, p);
            bool fl = Shot::lastWasFlush();
            button(R_RES_KIND, fl ? "Make shot" : "Make flush", p.button, p.fg);
            bool sure = confirmDelete == 0 && (int32_t)(millis() - confirmUntil) < 0;
            button(R_RES_DEL, sure ? "Sure?" : "Delete", sure ? p.red : p.button, sure ? p.ink : p.fg);
        } else {
            drawGraph(ix, 70, iw, 160, p);
        }
    }

    // ---------- pages ----------
    Rect R_CLOCK = {0, 0, 172, 62};
    Rect R_RECIPE = {176, 6, 140, 92};

    void drawHome(const Palette& p) {
        char b[48];
        // clock (tap = next theme)
        spr.setTextDatum(TL_DATUM);
        if(Net::timeValid()) {
            time_t now = time(nullptr);
            struct tm t;
            localtime_r(&now, &t);
            strftime(b, sizeof(b), "%H:%M", &t);
            spr.setTextColor(p.fg, p.bg);
        } else {
            strcpy(b, "--:--");
            spr.setTextColor(p.dim, p.bg);
        }
        spr.drawString(b, 10, 8, 7);
        // warm-up
        uint32_t left = Ui::warmupLeftS();
        if(Store::s.warmupMin > 0 && left > 0) {
            uint32_t total = (uint32_t)Store::s.warmupMin * 60;
            float frac = 1.0f - (float)left / total;
            spr.drawRect(10, 66, 158, 10, p.dim);
            spr.fillRect(11, 67, (int)(156 * frac), 8, p.orange);
            snprintf(b, sizeof(b), "Warming up %lu:%02lu", (unsigned long)(left / 60), (unsigned long)(left % 60));
            spr.setTextColor(p.orange, p.bg);
            spr.drawString(b, 10, 80, 2);
        } else if(Store::s.warmupMin) {
            spr.setTextColor(p.green, p.bg);
            spr.drawString("READY", 10, 66, 4);
        }
        // recipe card (tap left / right half = previous / next)
        const Preset& pr = Store::preset();
        spr.fillRoundRect(R_RECIPE.x, R_RECIPE.y, R_RECIPE.w, R_RECIPE.h, 8, p.button);
        int mx = R_RECIPE.x + R_RECIPE.w / 2;
        spr.fillTriangle(R_RECIPE.x + 6, 52, R_RECIPE.x + 15, 43, R_RECIPE.x + 15, 61, p.dim);
        int rx = R_RECIPE.x + R_RECIPE.w;
        spr.fillTriangle(rx - 6, 52, rx - 15, 43, rx - 15, 61, p.dim);
        spr.setTextDatum(TC_DATUM);
        spr.setTextColor(p.fg, p.button);
        spr.drawString(pr.name, mx, R_RECIPE.y + 12, 4);
        spr.setTextColor(p.dim, p.button);
        snprintf(b, sizeof(b), "%.0fg > %.0fg", pr.doseDg / 10.0f, pr.yieldDg / 10.0f);
        spr.drawString(b, mx, R_RECIPE.y + 44, 2);
        snprintf(b, sizeof(b), "%d s", pr.targetS);
        spr.drawString(b, mx, R_RECIPE.y + 64, 2);
        // last shot
        spr.setTextDatum(TL_DATUM);
        ShotRecord last;
        if(lastRealShot(last)) {
            float t = last.durationDs / 10.0f;
            snprintf(b, sizeof(b), "Last %.1f s", t);
            spr.setTextColor(resultColor(p, t) == p.accent ? p.fg : resultColor(p, t), p.bg);
            spr.drawString(b, 10, 108, 4);
            long ago = lastShotAgo(last);
            snprintf(b, sizeof(b), "%s   score %d", ago >= 0 ? fmtAgo(ago).c_str() : "", last.score);
            spr.setTextColor(p.dim, p.bg);
            spr.drawString(b, 10, 136, 2);
        } else {
            spr.setTextColor(p.dim, p.bg);
            spr.drawString("No shots yet", 10, 112, 4);
        }
        // reminders
        int y = 156;
        for(int i = 0; i < Shot::NUM_SERVICE && y < 186; i++) {
            if(Shot::serviceDue(i)) {
                snprintf(b, sizeof(b), "! %s due", Shot::serviceName(i));
                spr.setTextColor(p.orange, p.bg);
                spr.drawString(b, 10, y, 2);
                y += 16;
            }
        }
        // status line
        spr.setTextDatum(BL_DATUM);
        if(!Imu::present()) {
            spr.setTextColor(p.red, p.bg);
            strcpy(b, "No vibration sensor (check GY-521 on CN1)");
            spr.drawString(b, 10, CONTENT_H - 2, 2);
        } else if(Net::apMode()) {
            spr.setTextColor(p.accent, p.bg);
            spr.drawString("Wi-Fi setup: " AP_SSID, 10, CONTENT_H - 2, 2);
        } else if(Net::connected()) {
            spr.setTextColor(p.dim, p.bg);
            spr.drawString(Net::ip(), 10, CONTENT_H - 2, 2);
        } else {
            spr.setTextColor(p.dim, p.bg);
            spr.drawString("Wi-Fi off", 10, CONTENT_H - 2, 2);
        }
    }

    void drawStats(const Palette& p) {
        drawHeader("Stats", p);
        ShotStats st = Shot::stats();
        char b[40];
        int y = 38;
        auto row = [&](const char* label, const char* val, uint16_t c) {
            spr.setTextDatum(TL_DATUM);
            spr.setTextColor(p.dim, p.bg);
            spr.drawString(label, 8, y + 4, 2);
            spr.setTextDatum(TR_DATUM);
            spr.setTextColor(c, p.bg);
            spr.drawString(val, 166, y, 4);
            y += 27;
        };
        snprintf(b, sizeof(b), "%d", st.today);
        row(Net::timeValid() ? "Today" : "This session", b, p.fg);
        if(st.count) {
            snprintf(b, sizeof(b), "%.1fs", st.avgS);
            row("Average (10)", b, p.fg);
            snprintf(b, sizeof(b), "+/-%.1f", st.sdS);
            row("Consistency", b, st.sdS < 1.5f ? p.green : st.sdS < 3 ? p.orange : p.red);
            snprintf(b, sizeof(b), "%.0f", st.avgScore);
            row("Avg score", b, p.fg);
        } else {
            row("Average", "-", p.dim);
        }
        snprintf(b, sizeof(b), "%lu", (unsigned long)Store::c.lifetimeShots);
        row("Lifetime", b, p.fg);
        snprintf(b, sizeof(b), "%lu", (unsigned long)Store::c.lifetimeFlushes);
        row("Flushes", b, p.dim);

        // bar chart of the last 20 shots, oldest on the left
        const int gx = 180, gy = 40, gw = W - gx - 8, gh = 150;
        spr.drawRect(gx, gy, gw, gh, p.track);
        float times[20];
        int n = 0;
        for(int i = 0; i < Shot::historyCount() && n < 20; i++) {
            ShotRecord r;
            if(Shot::history(i, r) && !r.flush) times[n++] = r.durationDs / 10.0f;
        }
        const Preset& pr = Store::preset();
        float top = pr.targetS * 1.4f;
        for(int i = 0; i < n; i++) if(times[i] > top) top = times[i];
        if(top < 1) top = 1;
        int ty = gy + gh - 1 - (int)((gh - 2) * pr.targetS / top);
        for(int xx = gx + 1; xx < gx + gw - 1; xx += 4) spr.drawPixel(xx, ty, p.dim);
        int bw = (gw - 2) / 20;
        for(int i = 0; i < n; i++) {
            float t = times[n - 1 - i];
            int bh = (int)((gh - 2) * t / top);
            int x = gx + 1 + i * bw;
            uint16_t c = resultColor(p, t);
            spr.fillRect(x + 1, gy + gh - 1 - bh, bw - 2, bh, c);
        }
        spr.setTextDatum(TL_DATUM);
        spr.setTextColor(p.dim, p.bg);
        spr.drawString(n ? "last 20 shots" : "no shots yet", gx + 4, gy + gh + 2, 1);
    }

    // Log page layout
    const int LOG_Y = 36, LOG_ROW = 24, LOG_ROWS = 5;
    Rect R_LOG_UP = {268, 36, 48, 56};
    Rect R_LOG_DN = {268, 96, 48, 56};
    Rect R_LOG_KIND = {184, 164, 62, 36};
    Rect R_LOG_DEL = {252, 164, 64, 36};

    void drawHistory(const Palette& p) {
        char b[48];
        int n = Shot::historyCount();
        snprintf(b, sizeof(b), "Shot log (%d)", n);
        drawHeader(b, p);
        if(n == 0) {
            spr.setTextDatum(TL_DATUM);
            spr.setTextColor(p.dim, p.bg);
            spr.drawString("No shots yet", 8, 48, 4);
            return;
        }
        histSel = constrain(histSel, 0, n - 1);
        histTop = constrain(histTop, 0, max(0, n - LOG_ROWS));
        for(int r = 0; r < LOG_ROWS && histTop + r < n; r++) {
            ShotRecord rec;
            Shot::history(histTop + r, rec);
            int y = LOG_Y + r * LOG_ROW;
            bool sel = histTop + r == histSel;
            uint16_t bg = sel ? p.button : p.bg;
            if(sel) spr.fillRect(0, y, 264, LOG_ROW - 2, bg);
            char when[16] = "";
            if(rec.epoch && Net::timeValid()) {
                time_t t = rec.epoch;
                struct tm tmv;
                localtime_r(&t, &tmv);
                strftime(when, sizeof(when), "%d/%m %H:%M", &tmv);
            }
            float t = rec.durationDs / 10.0f;
            spr.setTextDatum(TL_DATUM);
            if(rec.flush) {
                spr.setTextColor(p.dim, bg);
                snprintf(b, sizeof(b), "%5.1fs  flush", t);
            } else {
                uint16_t c = resultColor(p, t);
                spr.setTextColor(c == p.accent ? p.fg : c, bg);
                snprintf(b, sizeof(b), "%5.1fs  %3d", t, rec.score);
            }
            spr.drawString(b, 6, y + 3, 2);
            spr.setTextColor(p.dim, bg);
            spr.drawString(when, 120, y + 3, 2);
        }
        arrowUp(R_LOG_UP, p.button, histTop > 0 ? p.fg : p.dim);
        arrowDown(R_LOG_DN, p.button, histTop + LOG_ROWS < n ? p.fg : p.dim);
        // details of the selected shot
        ShotRecord rec;
        Shot::history(histSel, rec);
        int y = LOG_Y + LOG_ROWS * LOG_ROW + 4;
        spr.drawFastHLine(0, y - 2, W, p.track);
        spr.setTextDatum(TL_DATUM);
        spr.setTextColor(p.fg, p.bg);
        snprintf(b, sizeof(b), "%.20s", rec.bean[0] ? rec.bean : "(no bean set)");
        spr.drawString(b, 8, y + 2, 2);
        spr.setTextColor(p.dim, p.bg);
        snprintf(b, sizeof(b), "grind %s  steady %d%%", rec.grind[0] ? rec.grind : "-", rec.steadiness);
        spr.drawString(b, 8, y + 20, 2);
        button(R_LOG_KIND, rec.flush ? "Shot" : "Flush", p.button, p.fg);
        bool sure = confirmDelete == histSel && (int32_t)(millis() - confirmUntil) < 0;
        button(R_LOG_DEL, sure ? "Sure?" : "Delete", sure ? p.red : p.button, sure ? p.ink : p.fg);
    }

    Rect serviceButton(int i) { return Rect{226, 38 + i * 52, 86, 42}; }

    void drawService(const Palette& p) {
        drawHeader("Service", p);
        char b[48];
        for(int i = 0; i < Shot::NUM_SERVICE; i++) {
            int y = 38 + i * 52;
            spr.setTextDatum(TL_DATUM);
            spr.setTextColor(Shot::serviceDue(i) ? p.orange : p.fg, p.bg);
            spr.drawString(Shot::serviceName(i), 8, y, 4);
            spr.setTextColor(p.dim, p.bg);
            spr.drawString(Shot::serviceStatus(i), 8, y + 26, 2);
            bool confirm = confirmService == i && (int32_t)(millis() - confirmUntil) < 0;
            button(serviceButton(i), confirm ? "Sure?" : "Done", confirm ? p.red : p.button,
                   confirm ? p.ink : p.fg, 4);
        }
        spr.setTextDatum(BL_DATUM);
        spr.setTextColor(p.dim, p.bg);
        snprintf(b, sizeof(b), "Lifetime: %lu shots, %lu flushes", (unsigned long)Store::c.lifetimeShots,
                 (unsigned long)Store::c.lifetimeFlushes);
        spr.drawString(b, 8, CONTENT_H - 2, 2);
    }

    Rect R_HOTSPOT = {40, 150, 240, 44};

    void drawWifi(const Palette& p) {
        drawHeader("Wi-Fi", p);
        int y = 38;
        spr.setTextDatum(TL_DATUM);
        auto line = [&](const String& s, uint16_t c, int font) {
            spr.setTextColor(c, p.bg);
            spr.drawString(s, 8, y, font);
            y += font == 4 ? 28 : 18;
        };
        if(Net::apMode()) {
            line("Setup hotspot is on", p.accent, 4);
            line("On your phone, join Wi-Fi  " AP_SSID, p.fg, 2);
            line("password  " AP_PASS, p.fg, 2);
            line("then open  http://192.168.4.1", p.fg, 2);
            line("and pick your home Wi-Fi.", p.dim, 2);
        } else if(Net::connected()) {
            line("Connected", p.green, 4);
            line(Net::ssid(), p.fg, 2);
            line("Open in a browser:", p.dim, 2);
            line("http://" + Net::ip() + "   or   http://" MDNS_NAME ".local", p.fg, 2);
            button(R_HOTSPOT, "Start setup hotspot", p.button, p.fg);
        } else {
            line(Store::wifiSsid().length() ? "Connecting..." : "Not set up", p.orange, 4);
            if(Store::wifiSsid().length()) line(Store::wifiSsid(), p.fg, 2);
            line("Start the hotspot, then join it", p.dim, 2);
            line("on your phone to pick your Wi-Fi.", p.dim, 2);
            button(R_HOTSPOT, "Start setup hotspot", p.button, p.fg);
        }
    }

    // Setup page layout
    const int SET_Y = 36, SET_ROW = 33, SET_ROWS = 5;
    Rect R_SET_UP = {268, 36, 48, 80};
    Rect R_SET_DN = {268, 120, 48, 80};

    void drawSetup(const Palette& p) {
        drawHeader("Setup", p);
        menuTop = constrain(menuTop, 0, NUM_ITEMS - SET_ROWS);
        for(int r = 0; r < SET_ROWS && menuTop + r < NUM_ITEMS; r++) {
            int i = menuTop + r;
            const Item& it = items[i];
            int y = SET_Y + r * SET_ROW;
            spr.fillRoundRect(0, y, 264, SET_ROW - 3, 5, p.track);
            spr.setTextDatum(ML_DATUM);
            spr.setTextColor(it.type == T_ACTION ? p.accent : p.fg, p.track);
            spr.drawString(it.name, 8, y + SET_ROW / 2 - 1, 2);
            spr.setTextDatum(MR_DATUM);
            spr.setTextColor(p.dim, p.track);
            spr.drawString(itemText(it), 256, y + SET_ROW / 2 - 1, 2);
        }
        arrowUp(R_SET_UP, p.button, menuTop > 0 ? p.fg : p.dim);
        arrowDown(R_SET_DN, p.button, menuTop + SET_ROWS < NUM_ITEMS ? p.fg : p.dim);
    }

    // edit overlay
    Rect R_EDIT_MINUS = {8, 92, 96, 76};
    Rect R_EDIT_PLUS = {216, 92, 96, 76};
    Rect R_EDIT_OK = {112, 120, 96, 48};

    void drawEdit(const Palette& p) {
        const Item& it = items[menuIdx];
        spr.setTextDatum(TL_DATUM);
        spr.setTextColor(p.accent, p.bg);
        spr.drawString(it.name, 8, 4, 4);
        spr.drawFastHLine(0, 30, W, p.track);
        String v = itemText(it);
        spr.setTextDatum(TC_DATUM);
        spr.setTextColor(p.fg, p.bg);
        if(it.type == T_FLOAT) spr.drawString(v, W / 2, 38, 7);
        else spr.drawString(v, W / 2, 46, 4);
        button(R_EDIT_MINUS, "-", p.button, p.fg, 4);
        button(R_EDIT_PLUS, "+", p.button, p.fg, 4);
        button(R_EDIT_OK, "OK", p.accent, p.ink, 4);
        // helper line
        char b[64] = "";
        if(it.ptr == &Store::s.vibThresh || it.ptr == &Store::s.pumpRatioMin) {
            VibWindow w = Imu::peek();
            snprintf(b, sizeof(b), "now %.2f   pump share %.0f%%", w.level, w.pumpRatio * 100);
        } else if(it.ptr == &Store::s.autoBright) {
            snprintf(b, sizeof(b), "light sensor %d", Extras::ldrRaw());
        } else if(it.ptr == &Store::s.panel || it.ptr == &Store::s.invert) {
            strcpy(b, "pick what makes the colours look right");
        }
        spr.setTextDatum(BC_DATUM);
        spr.setTextColor(p.dim, p.bg);
        spr.drawString(b, W / 2, CONTENT_H - 4, 2);
    }

    void drawCalib(const Palette& p) {
        spr.setTextDatum(TL_DATUM);
        spr.setTextColor(p.accent, p.bg);
        spr.drawString("Auto-calibrate", 8, 4, 4);
        spr.drawFastHLine(0, 30, W, p.track);
        int y = 40;
        auto line = [&](const char* s, uint16_t c, int font) {
            spr.setTextColor(c, p.bg);
            spr.drawString(s, 8, y, font);
            y += font == 4 ? 28 : 18;
        };
        char b[48];
        switch(cal.phase) {
            case 0:
                line("1. Keep the machine quiet,", p.fg, 2);
                line("   hands off.", p.fg, 2);
                snprintf(b, sizeof(b), "   %lu s", (unsigned long)(6 - min(6UL, (unsigned long)((millis() - cal.phaseStart) / 1000))));
                line(b, p.orange, 4);
                break;
            case 1:
                line("2. Run the pump now", p.fg, 4);
                line("   (flush the group, about 5 s)", p.fg, 2);
                snprintf(b, sizeof(b), "quiet max %.2f", cal.noiseMax);
                line(b, p.dim, 2);
                break;
            case 2:
                line("Measuring the pump...", p.green, 4);
                line("keep it running", p.fg, 2);
                break;
            case 3:
                line("Done. Stop the pump.", p.green, 4);
                snprintf(b, sizeof(b), "quiet %.2f   pump %.2f", cal.noiseMax, cal.pumpN ? cal.pumpSum / cal.pumpN : 0);
                line(b, p.dim, 2);
                snprintf(b, sizeof(b), "pump 50 Hz share %.0f%%", cal.pumpN ? cal.ratioSum / cal.pumpN * 100 : 0);
                line(b, p.dim, 2);
                snprintf(b, sizeof(b), "New threshold %.2f", cal.newThresh);
                line(b, p.fg, 4);
                break;
            case 4:
                line("No pump seen.", p.red, 4);
                line("Check the sensor is firmly", p.fg, 2);
                line("on the machine body.", p.fg, 2);
                break;
        }
        // live meter
        VibWindow w = Imu::peek();
        float th = Store::s.vibThresh * 4;
        int mw = (int)(140 * constrain(w.level / (th > 0 ? th : 1), 0.0f, 1.0f));
        spr.drawRect(170, 166, 142, 14, p.dim);
        spr.fillRect(171, 167, mw, 12, p.accent);
        snprintf(b, sizeof(b), "live %.2f", w.level);
        spr.setTextColor(p.dim, p.bg);
        spr.drawString(b, 8, 166, 2);
        // buttons
        button(Rect{8, 192, 140, 42}, "Cancel", p.button, p.fg, 4);
        if(cal.phase == 3) button(Rect{172, 192, 140, 42}, "Save", p.green, p.ink, 4);
        if(cal.phase == 4) button(Rect{172, 192, 140, 42}, "Retry", p.accent, p.ink, 4);
    }

    void drawTouchCal(const Palette& p) {
        spr.fillSprite(TFT_BLACK);
        int x = TC_X[tcStep], y = TC_Y[tcStep];
        spr.drawFastHLine(x - 14, y, 29, TFT_WHITE);
        spr.drawFastVLine(x, y - 14, 29, TFT_WHITE);
        spr.drawCircle(x, y, 6, TFT_RED);
        spr.setTextDatum(MC_DATUM);
        spr.setTextColor(TFT_WHITE, TFT_BLACK);
        char b[40];
        snprintf(b, sizeof(b), "Touch calibration %d / 3", tcStep + 1);
        spr.drawString(b, W / 2, H / 2 - 14, 4);
        spr.setTextColor(rgb(150, 150, 150), TFT_BLACK);
        spr.drawString("Press the centre of the cross", W / 2, H / 2 + 14, 2);
        spr.drawString("with a fingernail or stylus", W / 2, H / 2 + 32, 2);
    }

    void drawToast(const Palette& p) {
        if((int32_t)(millis() - toastUntil) >= 0) return;
        Rect r = {40, 90, 240, 44};
        spr.fillRoundRect(r.x, r.y, r.w, r.h, 8, p.accent);
        spr.setTextDatum(MC_DATUM);
        spr.setTextColor(p.ink, p.accent);
        spr.drawString(toast, W / 2, r.y + r.h / 2 + 1, 4);
    }

    void drawUpdating(const Palette& p) {
        spr.setTextDatum(MC_DATUM);
        spr.setTextColor(p.fg, p.bg);
        spr.drawString("Updating firmware...", W / 2, H / 2 - 24, 4);
        int pr = Net::updateProgress();
        spr.drawRect(30, H / 2, W - 60, 16, p.dim);
        spr.fillRect(31, H / 2 + 1, (W - 62) * pr / 100, 14, p.green);
        spr.setTextColor(p.dim, p.bg);
        spr.drawString("Don't unplug", W / 2, H / 2 + 40, 2);
    }

    bool shotScreen() {
        Shot::State s = Shot::state();
        return mode == M_PAGE && (s == Shot::RUNNING || s == Shot::ARMING || s == Shot::RESULT);
    }

    void render() {
        if(!sprOk) return;
        Palette p = pal();
        spr.fillSprite(p.bg);
        if(Net::updating()) drawUpdating(p);
        else if(mode == M_TOUCHCAL) drawTouchCal(p);
        else if(mode == M_CALIB) drawCalib(p);
        else if(shotScreen()) drawShot(p);
        else {
            if(mode == M_EDIT) drawEdit(p);
            else {
                switch(page) {
                    case HOME: drawHome(p); break;
                    case STATS: drawStats(p); break;
                    case HISTORY: drawHistory(p); break;
                    case SERVICE: drawService(p); break;
                    case WIFI: drawWifi(p); break;
                    case SETUP: drawSetup(p); break;
                    default: break;
                }
            }
            drawTabs(p);
        }
        drawToast(p);
        spr.pushSprite(0, 0);
    }

    void splash() {
        if(!sprOk) return;
        spr.fillSprite(TFT_BLACK);
        const int size = 200;
        int ox = (W - size) / 2, oy = 6;
        for(int y = 0; y < size; y++) {
            int sy = y * LOGO_SIZE / size;
            for(int x = 0; x < size; x++) {
                int sx = x * LOGO_SIZE / size;
                int idx = sy * LOGO_SIZE + sx;
                uint8_t byte = LOGO_4BPP[idx >> 1];
                uint8_t g = (idx & 1) ? (byte & 0x0F) : (byte >> 4);
                if(g) {
                    uint8_t v = g * 17;
                    spr.drawPixel(ox + x, oy + y, rgb(v, v, v));
                }
            }
        }
        spr.setTextDatum(BC_DATUM);
        spr.setTextColor(rgb(130, 130, 130), TFT_BLACK);
        spr.drawString("fw " FW_VERSION "   hold screen = touch calibration", W / 2, H - 4, 2);
        spr.pushSprite(0, 0);
    }

    // ---------- settings actions ----------
    void leaveSetup() {
        if(setupDirty) {
            Store::save();
            setupDirty = false;
            Extras::beep(Extras::B_SAVED);
            showToast("Saved");
        }
        Imu::setPumpHz(Store::s.pumpHz);
    }

    void gotoPage(Page pg) {
        if(page == SETUP && pg != SETUP) leaveSetup();
        if(mode == M_EDIT) mode = M_PAGE;
        page = pg;
        confirmService = -1;
        if(pg == SETUP) setupActivity = millis();
    }

    void applyItemSideEffects(const Item& it) {
        setupDirty = true;
        if(it.ptr == &Store::s.rotation || it.ptr == &Store::s.panel ||
           it.ptr == &Store::s.invert || it.ptr == &Store::s.swapRB) {
            setupPanel();
        }
        if(it.ptr == &Store::s.preset) refreshPresetItems();
        if(it.ptr == &Store::s.pumpHz) Imu::setPumpHz(Store::s.pumpHz);
    }

    void stepItem(int dir) {
        const Item& it = items[menuIdx];
        float v = itemGet(it);
        if(it.type == T_ENUM) {
            int n = (int)(it.maxV - it.minV) + 1;
            int iv = ((int)v - (int)it.minV + dir) % n;
            if(iv < 0) iv += n;
            itemSet(it, it.minV + iv);
        } else {
            float st = it.ptr == &Store::s.vibThresh ? thresholdStep(v, dir) : it.step;
            v = constrain(v + dir * st, it.minV, it.maxV);
            if(it.type == T_FLOAT) v = roundf(v * 100) / 100;
            itemSet(it, v);
        }
        applyItemSideEffects(it);
    }

    void startTouchCal() {
        tcStep = 0;
        tcWaitRelease = true;      // finger may still be down from the tap
        tcReleasedAt = 0;
        mode = M_TOUCHCAL;
    }

    void runAction(Action a) {
        switch(a) {
            case A_CALIB: calibStart(); break;
            case A_TOUCHCAL: startTouchCal(); break;
            case A_WIFI:
                leaveSetup();
                Net::startSetupHotspot();
                page = WIFI;
                break;
            case A_BEEP: Extras::testBeep(); break;
            case A_RESTART:
                leaveSetup();
                ESP.restart();
                break;
            default: break;
        }
    }

    // ---------- touch handling ----------
    void touchCalStep() {
        int rx, ry;
        bool t = Touch::raw(rx, ry);
        if(tcWaitRelease) {
            if(t) { tcReleasedAt = 0; return; }
            if(!tcReleasedAt) tcReleasedAt = millis();
            if(millis() - tcReleasedAt > 150) tcWaitRelease = false;
            return;
        }
        if(!t) return;
        // average a few readings while the finger rests
        long sx = 0, sy = 0;
        int n = 0;
        for(int i = 0; i < 16; i++) {
            if(Touch::raw(rx, ry)) { sx += rx; sy += ry; n++; }
            delay(4);
        }
        if(n < 8) return;
        tcRx[tcStep] = sx / n;
        tcRy[tcStep] = sy / n;
        Extras::beep(Extras::B_CLICK);
        tcStep++;
        tcWaitRelease = true;
        tcReleasedAt = 0;
        if(tcStep >= 3) {
            if(Touch::solveCalibration(TC_X, TC_Y, tcRx, tcRy)) {
                Store::save();
                showToast("Touch calibrated");
                Extras::beep(Extras::B_SAVED);
            } else {
                Touch::useDefaultCalibration();
                showToast("Try again");
                Extras::beep(Extras::B_ERROR);
                tcStep = 0;
                return;
            }
            mode = M_PAGE;
        }
    }

    void handleCalibTouch(const Touch::Info& in) {
        if(in.ev != Touch::TAP) return;
        if(Rect{8, 192, 140, 42}.hit(in.x, in.y)) {
            mode = M_PAGE;
            showToast("Cancelled");
            return;
        }
        if(Rect{172, 192, 140, 42}.hit(in.x, in.y)) {
            if(cal.phase == 3) {
                Store::s.vibThresh = cal.newThresh;
                Store::s.pumpRatioMin = cal.newRatio;
                Store::save();
                showToast("Threshold saved");
                mode = M_PAGE;
            } else if(cal.phase == 4) {
                calibStart();
            }
        }
    }

    void handleEditTouch(const Touch::Info& in) {
        setupActivity = millis();
        if(in.ev == Touch::DOWN) {
            if(R_EDIT_MINUS.hit(in.x, in.y)) { stepItem(-1); repeatDir = -1; repeatNext = millis() + TOUCH_REPEAT_DELAY_MS; }
            else if(R_EDIT_PLUS.hit(in.x, in.y)) { stepItem(1); repeatDir = 1; repeatNext = millis() + TOUCH_REPEAT_DELAY_MS; }
            return;
        }
        if(in.ev == Touch::TAP) {
            repeatDir = 0;
            if(R_EDIT_OK.hit(in.x, in.y)) mode = M_PAGE;
            else if(in.y >= TAB_Y) { mode = M_PAGE; gotoPage((Page)min(NUM_PAGES - 1, in.x / (W / NUM_PAGES))); }
        }
    }

    void editRepeat() {
        if(mode != M_EDIT || !repeatDir) return;
        if(!Touch::down()) { repeatDir = 0; return; }
        const Rect& r = repeatDir < 0 ? R_EDIT_MINUS : R_EDIT_PLUS;
        if(!r.hit(Touch::curX(), Touch::curY())) return;
        if((int32_t)(millis() - repeatNext) >= 0) {
            stepItem(repeatDir);
            repeatNext = millis() + TOUCH_REPEAT_MS;
        }
    }

    void handlePageTouch(const Touch::Info& in) {
        Shot::State s = Shot::state();
        if(s == Shot::RESULT && in.ev == Touch::TAP) {
            if(R_RES_KIND.hit(in.x, in.y)) {
                Shot::setFlush(0, !Shot::lastWasFlush());
                showToast(Shot::lastWasFlush() ? "Saved as flush" : "Saved as shot", 1200);
            } else if(R_RES_DEL.hit(in.x, in.y)) {
                if(confirmDelete == 0 && (int32_t)(millis() - confirmUntil) < 0) {
                    Shot::remove(0);
                    confirmDelete = -1;
                    showToast("Deleted", 1200);
                } else {
                    confirmDelete = 0;
                    confirmUntil = millis() + 3000;
                }
            } else {
                Shot::dismissResult();
            }
            return;
        }
        if(s == Shot::RUNNING || s == Shot::ARMING || s == Shot::RESULT) return;   // timer has the screen

        if(in.ev == Touch::TAP && in.y >= TAB_Y) {
            gotoPage((Page)min(NUM_PAGES - 1, in.x / (W / NUM_PAGES)));
            return;
        }
        if(page == SETUP) setupActivity = millis();

        switch(page) {
            case HOME:
                if(in.ev != Touch::TAP) break;
                if(R_RECIPE.hit(in.x, in.y)) {
                    int dir = in.x < R_RECIPE.x + R_RECIPE.w / 2 ? -1 : 1;
                    Store::s.preset = (Store::s.preset + NUM_PRESETS + dir) % NUM_PRESETS;
                    Store::save();
                    refreshPresetItems();
                    showToast(Store::preset().name, 1200);
                } else if(R_CLOCK.hit(in.x, in.y)) {
                    Store::s.theme = (Store::s.theme + 1) % NUM_THEMES;
                    Store::save();
                    showToast(THEME_NAMES[Store::s.theme], 1200);
                }
                break;
            case HISTORY: {
                int n = Shot::historyCount();
                if(in.ev == Touch::DRAG) {
                    histScroll -= in.dy / (float)LOG_ROW;
                    int whole = (int)histScroll;
                    if(whole) { histTop = constrain(histTop + whole, 0, max(0, n - LOG_ROWS)); histScroll -= whole; }
                } else if(in.ev == Touch::TAP) {
                    if(R_LOG_UP.hit(in.x, in.y)) histTop = max(0, histTop - LOG_ROWS + 1);
                    else if(R_LOG_DN.hit(in.x, in.y)) histTop = constrain(histTop + LOG_ROWS - 1, 0, max(0, n - LOG_ROWS));
                    else if(n && R_LOG_KIND.hit(in.x, in.y)) {
                        ShotRecord r;
                        if(Shot::history(histSel, r)) {
                            Shot::setFlush(histSel, !r.flush);
                            showToast(r.flush ? "Now a shot" : "Now a flush", 1200);
                        }
                    } else if(n && R_LOG_DEL.hit(in.x, in.y)) {
                        if(confirmDelete == histSel && (int32_t)(millis() - confirmUntil) < 0) {
                            Shot::remove(histSel);
                            confirmDelete = -1;
                            showToast("Deleted", 1200);
                        } else {
                            confirmDelete = histSel;
                            confirmUntil = millis() + 3000;
                        }
                    }
                    else if(in.x < 264 && in.y >= LOG_Y && in.y < LOG_Y + LOG_ROWS * LOG_ROW) {
                        int i = histTop + (in.y - LOG_Y) / LOG_ROW;
                        if(i < n) histSel = i;
                    }
                }
                break;
            }
            case SERVICE:
                if(in.ev != Touch::TAP) break;
                for(int i = 0; i < Shot::NUM_SERVICE; i++) {
                    if(!serviceButton(i).hit(in.x, in.y)) continue;
                    if(confirmService == i && (int32_t)(millis() - confirmUntil) < 0) {
                        Shot::serviceDone(i);
                        confirmService = -1;
                        showToast("Marked done");
                        Extras::beep(Extras::B_SAVED);
                    } else {
                        confirmService = i;
                        confirmUntil = millis() + 3000;
                    }
                }
                break;
            case WIFI:
                if(in.ev == Touch::TAP && !Net::apMode() && R_HOTSPOT.hit(in.x, in.y)) {
                    Net::startSetupHotspot();
                }
                break;
            case SETUP:
                if(in.ev == Touch::DRAG) {
                    menuScroll -= in.dy / (float)SET_ROW;
                    int whole = (int)menuScroll;
                    if(whole) { menuTop = constrain(menuTop + whole, 0, NUM_ITEMS - SET_ROWS); menuScroll -= whole; }
                } else if(in.ev == Touch::TAP) {
                    if(R_SET_UP.hit(in.x, in.y)) menuTop = max(0, menuTop - SET_ROWS + 1);
                    else if(R_SET_DN.hit(in.x, in.y)) menuTop = min(NUM_ITEMS - SET_ROWS, menuTop + SET_ROWS - 1);
                    else if(in.x < 264 && in.y >= SET_Y && in.y < SET_Y + SET_ROWS * SET_ROW) {
                        int i = menuTop + (in.y - SET_Y) / SET_ROW;
                        if(i >= NUM_ITEMS) break;
                        menuIdx = i;
                        if(items[i].type == T_ACTION) runAction(items[i].action);
                        else mode = M_EDIT;
                    }
                }
                break;
            default: break;
        }
    }
}

namespace Ui {

void begin() {
    bootMs = millis();
    lastWake = millis();
    ledcAttachChannel(PIN_TFT_BL, 5000, 8, CH_BL);
    setBacklight(0);
    setupPanel();
    refreshPresetItems();
    bool holdCal = false;
    if(Store::s.splash) {
        splash();
        setBacklight(Store::s.brightness);
        uint32_t t0 = millis();
        uint32_t heldSince = 0;
        int rx, ry;
        while(millis() - t0 < SPLASH_MS) {
            if(Touch::raw(rx, ry)) {
                if(!heldSince) heldSince = millis();
                if(millis() - heldSince > 1500) { holdCal = true; break; }
            } else if(heldSince) {
                break;   // a tap skips the logo
            }
            delay(20);
        }
    } else {
        // no logo: still allow "hold the screen at power-on" for calibration
        int rx, ry;
        uint32_t t0 = millis();
        while(millis() - t0 < 1500 && Touch::raw(rx, ry)) delay(20);
        holdCal = millis() - t0 >= 1500;
    }
    setBacklight(Store::s.brightness);
    if(holdCal) startTouchCal();
}

void loop() {
    Touch::Info in = mode == M_TOUCHCAL ? Touch::Info{Touch::NONE, 0, 0, 0} : Touch::poll();
    bool input = in.ev != Touch::NONE;

    if(swallowTouch) {
        if(!Touch::down() && in.ev != Touch::DOWN) swallowTouch = false;
        in.ev = Touch::NONE;
    }
    if(input && isAsleep) {
        // the first touch only wakes the screen
        isAsleep = false;
        swallowTouch = true;
        in.ev = Touch::NONE;
    }
    if(input || Touch::down()) lastWake = millis();
    if(Shot::pumpActive()) lastWake = millis();

    switch(mode) {
        case M_TOUCHCAL: touchCalStep(); break;
        case M_CALIB: handleCalibTouch(in); calibStep(); break;
        case M_EDIT: handleEditTouch(in); editRepeat(); break;
        default: handlePageTouch(in); break;
    }

    // settings save themselves after a minute without touching
    if(page == SETUP && setupDirty && mode != M_CALIB && mode != M_TOUCHCAL &&
       millis() - setupActivity > 60000) {
        mode = M_PAGE;
        leaveSetup();
    }

    // warm-up finished -> beep + phone notification once
    if(!readyNotified && Store::s.warmupMin > 0 && warmupLeftS() == 0) {
        readyNotified = true;
        Extras::beep(Extras::B_READY);
        if(Store::s.notifyReady) Net::notify("Machine ready", "Your E61 has warmed up. Time for coffee.");
    }

    // shot beeps
    Shot::State s = Shot::state();
    if(s == Shot::RUNNING && prevState != Shot::RUNNING) {
        Extras::beep(Extras::B_START);
        targetBeeped = false;
        if(mode == M_EDIT) mode = M_PAGE;      // the timer takes over the screen
    }
    if(s == Shot::RUNNING && !targetBeeped && Store::preset().targetS &&
       Shot::elapsedS() >= Store::preset().targetS) {
        targetBeeped = true;
        Extras::beep(Extras::B_TARGET);
    }
    if(s == Shot::RESULT && prevState == Shot::RUNNING && !Shot::lastWasFlush()) Extras::beep(Extras::B_END);
    prevState = s;

    // alert flash
    bool alerting = s == Shot::RUNNING && Store::s.alertS > 0 && Shot::elapsedS() >= Store::s.alertS;
    if(alerting) {
        if(millis() - alertToggle > 250) {
            alertToggle = millis();
            alertInv = !alertInv;
            tft.invertDisplay(alertInv ^ inverted());
        }
    } else if(alertInv) {
        alertInv = false;
        tft.invertDisplay(inverted());
    }

    updateBacklight();

    static uint32_t lastFrame = 0;
    uint32_t frameMs = (s == Shot::RUNNING || s == Shot::ARMING || mode == M_EDIT) ? 60 : 120;
    if(Shot::takeSensorLost()) {
        showToast("Sensor lost - check CN1", 4000);
        Extras::beep(Extras::B_ERROR);
    }
    if(!isAsleep && (millis() - lastFrame >= frameMs || input)) {
        lastFrame = millis();
        render();
    }
}

bool calibrating() { return mode == M_CALIB; }
bool asleep() { return isAsleep; }
bool nightTime() { return isNight(); }

void wake() {
    lastWake = millis();
    isAsleep = false;
}

void applyDisplaySettings() {
    setupPanel();
    refreshPresetItems();
    Imu::setPumpHz(Store::s.pumpHz);
}

void startTouchCalibration() {
    wake();
    startTouchCal();
}

uint32_t warmupLeftS() {
    if(Store::s.warmupMin == 0) return 0;
    uint32_t total = (uint32_t)Store::s.warmupMin * 60;
    uint32_t on = (millis() - bootMs) / 1000;
    return on >= total ? 0 : total - on;
}

uint32_t onSinceS() { return (millis() - bootMs) / 1000; }

void renderNow() {
    setBacklight(Store::s.brightness);
    render();
}

}
