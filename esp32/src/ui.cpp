#include "ui.h"
#include "config.h"
#include "settings.h"
#include "shot.h"
#include "imu.h"
#include "encoder.h"
#include "net.h"
#include <TFT_eSPI.h>
#include <time.h>
#include "../../include/logo.h"

namespace {
    TFT_eSPI tft;
    TFT_eSprite spr(&tft);
    int W = 128, H = 160;

    // ---------- panel variants (the 1.8" boards differ) ----------
    const uint8_t PANEL_TABS[] = {INITR_BLACKTAB, INITR_GREENTAB, INITR_GREENTAB2,
                                  INITR_GREENTAB3, INITR_REDTAB};
    const char* PANEL_NAMES[] = {"Black tab", "Green tab", "Green tab2",
                                 "Green tab3", "Red tab"};
    const int NUM_PANELS = 5;

    // ---------- themes ----------
    const char* THEME_NAMES[] = {"Classic", "Zones", "Digits", "Night", "Mono"};
    const int NUM_THEMES = 5;

    uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) {
        if(Store::s.swapRB) { uint8_t t = r; r = b; b = t; }
        return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
    }

    struct Palette {
        uint16_t bg, fg, dim, accent, green, orange, red, track;
    };

    Palette pal() {
        Palette p;
        p.bg = rgb(0, 0, 0);
        p.fg = rgb(255, 255, 255);
        p.dim = rgb(130, 130, 130);
        p.accent = rgb(0, 200, 255);
        p.green = rgb(0, 220, 80);
        p.orange = rgb(255, 150, 0);
        p.red = rgb(255, 40, 40);
        p.track = rgb(40, 40, 40);
        switch(Store::s.theme) {
            case 3: // Night: everything dark red
                p.fg = rgb(200, 30, 20); p.dim = rgb(110, 20, 10);
                p.accent = p.green = p.orange = p.red = rgb(200, 30, 20);
                p.track = rgb(40, 5, 0);
                break;
            case 4: // Mono
                p.accent = p.green = p.orange = p.red = rgb(255, 255, 255);
                break;
        }
        return p;
    }

    uint16_t zoneColor(const Palette& p, float t) {
        if(Store::s.theme == 0) return p.accent;   // Classic: one colour
        const Preset& pr = Store::preset();
        if(t < pr.greenEndS) return p.green;
        if(t < pr.orangeEndS) return p.orange;
        return p.red;
    }

    // ---------- modes ----------
    enum Page { HOME, STATS, HISTORY, SERVICE, WIFI, NUM_PAGES };
    const char* PAGE_NAMES[] = {"Home", "Stats", "History", "Service", "Wi-Fi"};
    enum Mode { M_PAGE, M_FOCUS, M_MENU, M_EDIT, M_CALIB };
    Page page = HOME;
    Mode mode = M_PAGE;
    int focusIdx = 0;       // history scroll / service row
    int menuIdx = 0;
    int menuTop = 0;
    uint32_t menuActivity = 0;
    uint32_t toastUntil = 0;
    char toast[40] = "";
    uint32_t bootMs = 0;
    bool readyNotified = false;

    // backlight
    bool asleep = false;
    uint32_t lastWake = 0;
    int curDuty = -1;

    // alert flash
    bool alertInv = false;
    uint32_t alertToggle = 0;

    void showToast(const char* msg, uint32_t ms = 2000) {
        strlcpy(toast, msg, sizeof(toast));
        toastUntil = millis() + ms;
    }

    // ---------- calibration ----------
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
                if(t > 1000) {   // let hands settle after the button press
                    cal.noiseSum += w.level; cal.noiseN++;
                    if(w.level > cal.noiseMax) cal.noiseMax = w.level;
                }
                if(t > 6000) { cal.phase = 1; cal.phaseStart = millis(); }
                break;
            case 1: {
                float trigger = max(cal.noiseMax * 3.0f, 0.03f);
                if(w.level > trigger) { cal.phase = 2; cal.phaseStart = millis(); }
                else if(t > 30000) cal.phase = 4;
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
                }
                break;
        }
    }

    // ---------- menu ----------
    enum ItemType { T_FLOAT, T_U8, T_U16, T_ENUM, T_ACTION };
    enum Action { A_NONE, A_CALIB, A_WIFI, A_SAVE };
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
    const char* ROT_NAMES[] = {"0", "90", "180", "270"};
    const char* presetNames[NUM_PRESETS];

    // Recipe fields point at the active preset; refreshed when it changes
    Item items[] = {
        {"Threshold", T_FLOAT, &Store::s.vibThresh, 0.02f, 20.0f, 0, nullptr, 0, A_NONE, ""},
        {"Auto-calibrate", T_ACTION, nullptr, 0, 0, 0, nullptr, 0, A_CALIB, ""},
        {"Pump filter", T_ENUM, &Store::s.pumpFilter, 0, 1, 1, OFFON, 2, A_NONE, ""},
        {"Filter min", T_FLOAT, &Store::s.pumpRatioMin, 0.05f, 0.9f, 0.05f, nullptr, 0, A_NONE, ""},
        {"Start delay", T_U16, &Store::s.startDebounceMs, 0, 5000, 250, nullptr, 0, A_NONE, "ms"},
        {"Stop delay", T_U16, &Store::s.stopDelayMs, 250, 5000, 250, nullptr, 0, A_NONE, "ms"},
        {"Flush under", T_U8, &Store::s.flushUnderS, 0, 30, 1, nullptr, 0, A_NONE, "s"},
        {"Alert at", T_U8, &Store::s.alertS, 0, 60, 1, nullptr, 0, A_NONE, "s"},
        {"Recipe", T_ENUM, &Store::s.preset, 0, NUM_PRESETS - 1, 1, presetNames, NUM_PRESETS, A_NONE, ""},
        {"Target time", T_U8, nullptr, 10, 60, 1, nullptr, 0, A_NONE, "s"},
        {"Green until", T_U8, nullptr, 0, 60, 1, nullptr, 0, A_NONE, "s"},
        {"Orange until", T_U8, nullptr, 0, 60, 1, nullptr, 0, A_NONE, "s"},
        {"Theme", T_ENUM, &Store::s.theme, 0, NUM_THEMES - 1, 1, THEME_NAMES, NUM_THEMES, A_NONE, ""},
        {"Rotation", T_ENUM, &Store::s.rotation, 0, 3, 1, ROT_NAMES, 4, A_NONE, ""},
        {"Panel type", T_ENUM, &Store::s.panel, 0, NUM_PANELS - 1, 1, PANEL_NAMES, NUM_PANELS, A_NONE, ""},
        {"Swap red/blue", T_ENUM, &Store::s.swapRB, 0, 1, 1, OFFON, 2, A_NONE, ""},
        {"Invert", T_ENUM, &Store::s.invert, 0, 1, 1, OFFON, 2, A_NONE, ""},
        {"Brightness", T_U8, &Store::s.brightness, 5, 100, 5, nullptr, 0, A_NONE, "%"},
        {"Night dim", T_U8, &Store::s.nightDim, 0, 100, 5, nullptr, 0, A_NONE, "%"},
        {"Night from", T_U8, &Store::s.nightFrom, 0, 23, 1, nullptr, 0, A_NONE, "h"},
        {"Night to", T_U8, &Store::s.nightTo, 0, 23, 1, nullptr, 0, A_NONE, "h"},
        {"Sleep after", T_U8, &Store::s.sleepMin, 0, 60, 1, nullptr, 0, A_NONE, "min"},
        {"Warm-up", T_U8, &Store::s.warmupMin, 0, 60, 1, nullptr, 0, A_NONE, "min"},
        {"Backflush every", T_U16, &Store::s.backflushEvery, 0, 300, 5, nullptr, 0, A_NONE, ""},
        {"Descale days", T_U16, &Store::s.descaleDays, 0, 365, 5, nullptr, 0, A_NONE, ""},
        {"Gasket days", T_U16, &Store::s.gasketDays, 0, 730, 30, nullptr, 0, A_NONE, ""},
        {"Pump Hz", T_U8, &Store::s.pumpHz, 50, 60, 10, nullptr, 0, A_NONE, "Hz"},
        {"Boot logo", T_ENUM, &Store::s.splash, 0, 1, 1, OFFON, 2, A_NONE, ""},
        {"Wi-Fi setup", T_ACTION, nullptr, 0, 0, 0, nullptr, 0, A_WIFI, ""},
        {"Save & exit", T_ACTION, nullptr, 0, 0, 0, nullptr, 0, A_SAVE, ""},
    };
    const int NUM_ITEMS = sizeof(items) / sizeof(items[0]);
    const int IDX_TARGET = 9, IDX_GREEN = 10, IDX_ORANGE = 11;

    void refreshPresetItems() {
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
            case T_ACTION: return "";
            case T_ENUM: {
                int v = (int)itemGet(it);
                return (v >= 0 && v < it.nLabels) ? String(it.labels[v]) : String(v);
            }
            case T_FLOAT:
                snprintf(b, sizeof(b), "%.2f", itemGet(it));
                return b;
            default:
                if(it.ptr == &Store::s.alertS && Store::s.alertS == 0) return "Off";
                if(it.ptr == &Store::s.sleepMin && Store::s.sleepMin == 0) return "Never";
                if(it.ptr == &Store::s.warmupMin && Store::s.warmupMin == 0) return "Off";
                if((it.ptr == &Store::s.backflushEvery || it.ptr == &Store::s.descaleDays ||
                    it.ptr == &Store::s.gasketDays) && itemGet(it) == 0) return "Off";
                snprintf(b, sizeof(b), "%d%s", (int)itemGet(it), it.unit);
                return b;
        }
    }

    // ---------- display helpers ----------
    void setupPanel() {
        uint8_t idx = Store::s.panel < NUM_PANELS ? Store::s.panel : 0;
        tft.init(PANEL_TABS[idx]);
        tft.setRotation(Store::s.rotation & 3);
        tft.invertDisplay(Store::s.invert);
        tft.fillScreen(TFT_BLACK);
        int nw = tft.width(), nh = tft.height();
        if(nw != W || nh != H || !spr.created()) {
            if(spr.created()) spr.deleteSprite();
            W = nw; H = nh;
            spr.setColorDepth(16);
            spr.createSprite(W, H);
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
        bool busy = s == Shot::RUNNING || s == Shot::RESULT || mode != M_PAGE || mode == M_CALIB;
        uint32_t idleFor = millis() - lastWake;
        if(!busy && Store::s.sleepMin > 0 && idleFor > (uint32_t)Store::s.sleepMin * 60000UL) {
            asleep = true;
        }
        if(busy) asleep = false;
        int pct = asleep ? 0 : (isNight() && !busy ? Store::s.nightDim : Store::s.brightness);
        if(!asleep && pct < 3) pct = 3;  // never fully dark while awake
        setBacklight(pct);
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
            // newest data on the right; squeeze if longer than the box
            int idx = n <= cols ? i : (int)((long)i * n / cols);
            if(n <= cols && i >= n) break;
            int v = tr[idx] * (h - 2) / 255;
            spr.drawFastVLine(x + 1 + i, y + h - 1 - v, v, p.accent);
        }
    }

    String fmtAgo(uint32_t s) {
        char b[24];
        if(s < 60) snprintf(b, sizeof(b), "%lus ago", (unsigned long)s);
        else if(s < 3600) snprintf(b, sizeof(b), "%lum ago", (unsigned long)(s / 60));
        else if(s < 86400) snprintf(b, sizeof(b), "%luh%02lum ago", (unsigned long)(s / 3600), (unsigned long)((s / 60) % 60));
        else snprintf(b, sizeof(b), "%lud ago", (unsigned long)(s / 86400));
        return b;
    }

    // seconds since the last real shot, or -1
    long lastShotAgo() {
        const ShotRecord* r = nullptr;
        ShotRecord tmp;
        for(int i = 0; i < Shot::historyCount(); i++) {
            if(Shot::history(i, tmp) && !tmp.flush) { r = &tmp; break; }
        }
        if(!r) return -1;
        if(r->epoch && Net::timeValid()) return (long)(time(nullptr) - (time_t)r->epoch);
        if(Shot::lastShotEndMs()) return (millis() - Shot::lastShotEndMs()) / 1000;
        return -1;
    }

    void drawHeader(const char* title, const Palette& p) {
        spr.setTextDatum(TL_DATUM);
        spr.setTextColor(p.accent, p.bg);
        spr.drawString(title, 2, 2, 2);
        // page dots
        for(int i = 0; i < NUM_PAGES; i++) {
            int x = W - 6 - (NUM_PAGES - 1 - i) * 7;
            if(i == page) spr.fillCircle(x, 9, 2, p.fg);
            else spr.drawCircle(x, 9, 2, p.dim);
        }
        spr.drawFastHLine(0, 19, W, p.track);
    }

    // ---------- screens ----------
    void drawShot(const Palette& p) {
        Shot::State s = Shot::state();
        float t = Shot::elapsedS();
        const Preset& pr = Store::preset();
        uint16_t col = zoneColor(p, t);
        bool portrait = H >= W;
        int cx, cy, r;
        if(portrait) { cx = W / 2; cy = 62; r = 60; }
        else { cx = 62; cy = H / 2; r = 60; }

        if(Store::s.theme == 2) {
            // Digits theme: no ring, huge coloured number, thin bar
            int barY = portrait ? 118 : H - 8;
            int barW = portrait ? W : 124;
            spr.fillRect(0, barY, barW, 4, p.track);
            float frac = pr.targetS ? t / pr.targetS : 0;
            spr.fillRect(0, barY, (int)(barW * constrain(frac, 0.0f, 1.0f)), 4, col);
        } else {
            drawRing(cx, cy, r, 8, pr.targetS ? t / pr.targetS : 0, col, p);
        }

        char b[16];
        int whole = (int)t;
        snprintf(b, sizeof(b), "%d", whole);
        spr.setTextDatum(MC_DATUM);
        spr.setTextColor(Store::s.theme == 2 ? col : p.fg, p.bg);
        spr.drawString(b, cx, cy - 4, 7);
        snprintf(b, sizeof(b), ".%d", (int)((t - whole) * 10) % 10);
        spr.setTextColor(p.dim, p.bg);
        spr.drawString(b, cx, cy + 34, 2);

        // info area: below the ring (portrait) or to the right (landscape)
        int ix = portrait ? 0 : 126, iy = portrait ? 124 : 4;
        int iw = portrait ? W : W - 128;
        spr.setTextDatum(TL_DATUM);
        if(s == Shot::RESULT) {
            const ShotRecord* last = Shot::last();
            if(Shot::lastWasFlush()) {
                spr.setTextColor(p.dim, p.bg);
                spr.drawString("Flush", ix + 2, iy + 2, portrait ? 2 : 1);
            } else if(last) {
                spr.setTextColor(p.fg, p.bg);
                snprintf(b, sizeof(b), portrait ? "Score %d" : "%d pts", last->score);
                spr.drawString(b, ix + 2, iy + 2, portrait ? 2 : 1);
                spr.setTextColor(p.dim, p.bg);
                snprintf(b, sizeof(b), portrait ? "steady %d%%" : "st %d%%", last->steadiness);
                spr.drawString(b, ix + 2, iy + 20, 1);
            }
            if(!portrait) drawGraph(ix, iy + 40, iw - 2, 60, p);
            else {
                char rb[24];
                snprintf(rb, sizeof(rb), "%.0fg>%.0fg", pr.doseDg / 10.0f, pr.yieldDg / 10.0f);
                spr.setTextColor(p.dim, p.bg);
                spr.drawString(rb, W - 2 - spr.textWidth(rb, 1), iy + 20, 1);
            }
        } else {
            if(portrait) {
                drawGraph(0, iy, W, H - iy, p);
            } else {
                spr.setTextColor(p.dim, p.bg);
                spr.drawString(pr.name, ix + 1, iy + 2, 1);
                snprintf(b, sizeof(b), "%.0f>%.0f", pr.doseDg / 10.0f, pr.yieldDg / 10.0f);
                spr.drawString(b, ix + 1, iy + 14, 1);
                drawGraph(ix, iy + 40, iw - 2, H - iy - 44, p);
            }
        }
    }

    void drawHome(const Palette& p) {
        drawHeader("E61 Timer", p);
        int y = 24;
        spr.setTextDatum(TC_DATUM);
        // clock
        char b[40];
        if(Net::timeValid()) {
            time_t now = time(nullptr);
            struct tm t;
            localtime_r(&now, &t);
            strftime(b, sizeof(b), "%H:%M", &t);
            spr.setTextColor(p.fg, p.bg);
            spr.drawString(b, W / 2, y, 4);
        } else {
            spr.setTextColor(p.dim, p.bg);
            spr.drawString("--:--", W / 2, y, 4);
        }
        y += 30;
        // warm-up
        uint32_t left = Ui::warmupLeftS();
        if(Store::s.warmupMin > 0 && left > 0) {
            uint32_t total = (uint32_t)Store::s.warmupMin * 60;
            float frac = 1.0f - (float)left / total;
            spr.drawRect(8, y, W - 16, 8, p.dim);
            spr.fillRect(9, y + 1, (int)((W - 18) * frac), 6, p.orange);
            snprintf(b, sizeof(b), "Warming %lu:%02lu", (unsigned long)(left / 60), (unsigned long)(left % 60));
            spr.setTextColor(p.orange, p.bg);
            spr.drawString(b, W / 2, y + 10, 2);
        } else {
            spr.setTextColor(p.green, p.bg);
            spr.drawString(Store::s.warmupMin ? "READY" : "", W / 2, y + 4, 4);
        }
        y += 30;
        // recipe
        const Preset& pr = Store::preset();
        spr.setTextColor(p.fg, p.bg);
        spr.drawString(pr.name, W / 2, y, 2);
        snprintf(b, sizeof(b), "%.0fg > %.0fg  %ds", pr.doseDg / 10.0f, pr.yieldDg / 10.0f, pr.targetS);
        spr.setTextColor(p.dim, p.bg);
        spr.drawString(b, W / 2, y + 16, 1);
        y += 28;
        // last shot
        const ShotRecord* last = nullptr;
        ShotRecord tmp;
        for(int i = 0; i < Shot::historyCount(); i++) {
            if(Shot::history(i, tmp) && !tmp.flush) { last = &tmp; break; }
        }
        if(last) {
            long ago = lastShotAgo();
            snprintf(b, sizeof(b), "Last %.1fs %s", last->durationDs / 10.0f,
                     ago >= 0 ? fmtAgo(ago).c_str() : "");
            spr.setTextColor(p.fg, p.bg);
            spr.drawString(b, W / 2, y, 1);
        }
        y += 12;
        // reminders
        int due = Shot::dueCount();
        if(due) {
            for(int i = 0; i < Shot::NUM_SERVICE; i++) {
                if(Shot::serviceDue(i)) {
                    snprintf(b, sizeof(b), "! %s due", Shot::serviceName(i));
                    spr.setTextColor(p.orange, p.bg);
                    spr.drawString(b, W / 2, y, 1);
                    y += 10;
                    if(y > H - 20) break;
                }
            }
        }
        // status line
        spr.setTextDatum(BC_DATUM);
        if(!Imu::present()) {
            spr.setTextColor(p.red, p.bg);
            spr.drawString("No vibration sensor", W / 2, H - 1, 1);
        } else if(Net::apMode()) {
            spr.setTextColor(p.accent, p.bg);
            spr.drawString("Wi-Fi setup: " AP_SSID, W / 2, H - 1, 1);
        } else if(Net::connected()) {
            spr.setTextColor(p.dim, p.bg);
            spr.drawString(Net::ip(), W / 2, H - 1, 1);
        } else {
            spr.setTextColor(p.dim, p.bg);
            spr.drawString("Wi-Fi off", W / 2, H - 1, 1);
        }
    }

    void drawStats(const Palette& p) {
        drawHeader("Stats", p);
        ShotStats st = Shot::stats();
        char b[40];
        int y = 26;
        spr.setTextDatum(TL_DATUM);
        auto row = [&](const char* label, const char* val, uint16_t c) {
            spr.setTextColor(p.dim, p.bg);
            spr.drawString(label, 4, y, 2);
            spr.setTextColor(c, p.bg);
            spr.drawString(val, W - 4 - spr.textWidth(val, 2), y, 2);
            y += 18;
        };
        snprintf(b, sizeof(b), "%d", st.today);
        row(Net::timeValid() ? "Today" : "This session", b, p.fg);
        if(st.count) {
            snprintf(b, sizeof(b), "%.1fs", st.avgS);
            row("Avg (10)", b, p.fg);
            snprintf(b, sizeof(b), "+/-%.1fs", st.sdS);
            row("Consistency", b, st.sdS < 1.5f ? p.green : st.sdS < 3 ? p.orange : p.red);
            snprintf(b, sizeof(b), "%.0f", st.avgScore);
            row("Avg score", b, p.fg);
        } else {
            row("Avg", "-", p.dim);
        }
        snprintf(b, sizeof(b), "%lu", (unsigned long)Store::c.lifetimeShots);
        row("Lifetime", b, p.fg);
        snprintf(b, sizeof(b), "%lu", (unsigned long)Store::c.lifetimeFlushes);
        row("Flushes", b, p.dim);
    }

    void drawHistory(const Palette& p) {
        drawHeader(mode == M_FOCUS ? "History *" : "History", p);
        int n = Shot::historyCount();
        spr.setTextDatum(TL_DATUM);
        if(n == 0) {
            spr.setTextColor(p.dim, p.bg);
            spr.drawString("No shots yet", 4, 30, 2);
            return;
        }
        int rows = (H - 22 - (mode == M_FOCUS ? 22 : 0)) / 12;
        int top = 0;
        if(mode == M_FOCUS) {
            focusIdx = constrain(focusIdx, 0, n - 1);
            if(focusIdx >= rows) top = focusIdx - rows + 1;
        }
        char b[40];
        for(int r = 0; r < rows && top + r < n; r++) {
            ShotRecord rec;
            Shot::history(top + r, rec);
            int y = 22 + r * 12;
            bool sel = mode == M_FOCUS && top + r == focusIdx;
            if(sel) spr.fillRect(0, y - 1, W, 11, p.track);
            char when[8] = "";
            if(rec.epoch && Net::timeValid()) {
                time_t t = rec.epoch;
                struct tm tmv;
                localtime_r(&t, &tmv);
                strftime(when, sizeof(when), "%H:%M", &tmv);
            }
            if(rec.flush) {
                snprintf(b, sizeof(b), "%5.1fs flush %s", rec.durationDs / 10.0f, when);
                spr.setTextColor(p.dim, sel ? p.track : p.bg);
            } else {
                snprintf(b, sizeof(b), "%5.1fs %3d  %s", rec.durationDs / 10.0f, rec.score, when);
                float t = rec.durationDs / 10.0f;
                spr.setTextColor(zoneColor(p, t) == p.accent ? p.fg : zoneColor(p, t), sel ? p.track : p.bg);
            }
            spr.drawString(b, 2, y, 1);
        }
        if(mode == M_FOCUS) {
            ShotRecord rec;
            Shot::history(focusIdx, rec);
            spr.drawFastHLine(0, H - 22, W, p.track);
            spr.setTextColor(p.fg, p.bg);
            snprintf(b, sizeof(b), "%s", rec.bean[0] ? rec.bean : "(no bean set)");
            spr.drawString(b, 2, H - 20, 1);
            spr.setTextColor(p.dim, p.bg);
            snprintf(b, sizeof(b), "grind %s  %s", rec.grind[0] ? rec.grind : "-",
                     rec.preset < NUM_PRESETS ? Store::s.presets[rec.preset].name : "");
            spr.drawString(b, 2, H - 10, 1);
        }
    }

    void drawService(const Palette& p) {
        drawHeader(mode == M_FOCUS ? "Service *" : "Service", p);
        int y = 24;
        spr.setTextDatum(TL_DATUM);
        for(int i = 0; i < Shot::NUM_SERVICE; i++) {
            bool sel = mode == M_FOCUS && focusIdx == i;
            if(sel) spr.fillRect(0, y - 1, W, 34, p.track);
            uint16_t bg = sel ? p.track : p.bg;
            spr.setTextColor(Shot::serviceDue(i) ? p.orange : p.fg, bg);
            spr.drawString(Shot::serviceName(i), 4, y, 2);
            spr.setTextColor(p.dim, bg);
            spr.drawString(Shot::serviceStatus(i), 4, y + 17, 1);
            y += 36;
        }
        spr.setTextColor(p.dim, p.bg);
        spr.drawString(mode == M_FOCUS ? "Hold = mark done" : "Push = select", 4, H - 10, 1);
    }

    void drawWifi(const Palette& p) {
        drawHeader("Wi-Fi", p);
        int y = 24;
        spr.setTextDatum(TL_DATUM);
        auto line = [&](const String& s, uint16_t c, int font) {
            spr.setTextColor(c, p.bg);
            spr.drawString(s, 4, y, font);
            y += font == 2 ? 17 : 11;
        };
        if(Net::apMode()) {
            line("Setup hotspot on", p.accent, 2);
            line("Join on your phone:", p.dim, 1);
            line(AP_SSID, p.fg, 2);
            line("Password:", p.dim, 1);
            line(AP_PASS, p.fg, 2);
            line("then open", p.dim, 1);
            line("192.168.4.1", p.fg, 2);
        } else if(Net::connected()) {
            line("Connected", p.green, 2);
            line(Net::ssid(), p.fg, 1);
            line("Open in browser:", p.dim, 1);
            line(Net::ip(), p.fg, 2);
            line(MDNS_NAME ".local", p.fg, 1);
            y += 6;
            line("Push = setup hotspot", p.dim, 1);
        } else {
            line(Store::wifiSsid().length() ? "Connecting..." : "Not set up", p.orange, 2);
            if(Store::wifiSsid().length()) line(Store::wifiSsid(), p.fg, 1);
            y += 6;
            line("Push = setup hotspot", p.dim, 1);
        }
    }

    void drawMenu(const Palette& p) {
        spr.setTextDatum(TL_DATUM);
        spr.setTextColor(p.accent, p.bg);
        spr.drawString(mode == M_EDIT ? "Turn to change" : "Settings", 2, 2, 2);
        spr.drawFastHLine(0, 19, W, p.track);
        const int rowH = 12;
        int rows = (H - 22 - 14) / rowH;
        if(menuIdx < menuTop) menuTop = menuIdx;
        if(menuIdx >= menuTop + rows) menuTop = menuIdx - rows + 1;
        for(int r = 0; r < rows && menuTop + r < NUM_ITEMS; r++) {
            int i = menuTop + r;
            const Item& it = items[i];
            int y = 22 + r * rowH;
            bool sel = i == menuIdx;
            uint16_t bg = sel ? (mode == M_EDIT ? p.accent : p.track) : p.bg;
            uint16_t fg = sel && mode == M_EDIT ? rgb(0, 0, 0) : p.fg;
            if(sel) spr.fillRect(0, y - 1, W, rowH, bg);
            spr.setTextColor(fg, bg);
            spr.drawString(it.name, 3, y + 1, 1);
            String v = itemText(it);
            spr.drawString(v, W - 3 - spr.textWidth(v, 1), y + 1, 1);
        }
        // live readings help with threshold / filter
        const Item& cur = items[menuIdx];
        spr.setTextDatum(BL_DATUM);
        spr.setTextColor(p.dim, p.bg);
        char b[40] = "Hold = save & exit";
        if(cur.ptr == &Store::s.vibThresh || cur.ptr == &Store::s.pumpRatioMin) {
            VibWindow w = Imu::peek();
            snprintf(b, sizeof(b), "now %.2f  pump %.0f%%", w.level, w.pumpRatio * 100);
        }
        spr.drawString(b, 2, H - 1, 1);
    }

    void drawCalib(const Palette& p) {
        spr.setTextDatum(TL_DATUM);
        spr.setTextColor(p.accent, p.bg);
        spr.drawString("Calibrate", 2, 2, 2);
        spr.drawFastHLine(0, 19, W, p.track);
        int y = 26;
        auto line = [&](const char* s, uint16_t c, int font) {
            spr.setTextColor(c, p.bg);
            spr.drawString(s, 4, y, font);
            y += font == 2 ? 17 : 11;
        };
        char b[40];
        VibWindow w = Imu::peek();
        switch(cal.phase) {
            case 0:
                line("1. Keep the machine", p.fg, 1);
                line("   quiet, hands off", p.fg, 1);
                snprintf(b, sizeof(b), "   %lus", (unsigned long)(6 - min(6UL, (unsigned long)((millis() - cal.phaseStart) / 1000))));
                line(b, p.orange, 2);
                break;
            case 1:
                line("2. Run the pump now", p.fg, 1);
                line("   (flush the group)", p.fg, 1);
                snprintf(b, sizeof(b), "quiet max %.2f", cal.noiseMax);
                line(b, p.dim, 1);
                break;
            case 2:
                line("Measuring pump...", p.green, 2);
                line("keep it running", p.fg, 1);
                break;
            case 3:
                line("Done. Stop the pump.", p.green, 1);
                snprintf(b, sizeof(b), "quiet %.2f", cal.noiseMax); line(b, p.dim, 1);
                snprintf(b, sizeof(b), "pump  %.2f", cal.pumpN ? cal.pumpSum / cal.pumpN : 0); line(b, p.dim, 1);
                snprintf(b, sizeof(b), "pump 50Hz %.0f%%", cal.pumpN ? cal.ratioSum / cal.pumpN * 100 : 0); line(b, p.dim, 1);
                snprintf(b, sizeof(b), "Thresh %.2f", cal.newThresh); line(b, p.fg, 2);
                line("Push = save", p.accent, 1);
                line("Hold = cancel", p.dim, 1);
                break;
            case 4:
                line("No pump seen.", p.red, 2);
                line("Check the sensor is", p.fg, 1);
                line("on the machine body.", p.fg, 1);
                line("Push = try again", p.accent, 1);
                line("Hold = cancel", p.dim, 1);
                break;
        }
        snprintf(b, sizeof(b), "live %.2f", w.level);
        spr.setTextDatum(BL_DATUM);
        spr.setTextColor(p.dim, p.bg);
        spr.drawString(b, 2, H - 1, 1);
    }

    void drawToast(const Palette& p) {
        if((int32_t)(millis() - toastUntil) >= 0) return;
        int h = 20;
        int y = H / 2 - h / 2;
        spr.fillRect(4, y, W - 8, h, p.accent);
        spr.setTextDatum(MC_DATUM);
        spr.setTextColor(rgb(0, 0, 0), p.accent);
        spr.drawString(toast, W / 2, y + h / 2, 2);
    }

    void drawUpdating(const Palette& p) {
        spr.setTextDatum(MC_DATUM);
        spr.setTextColor(p.fg, p.bg);
        spr.drawString("Updating...", W / 2, H / 2 - 12, 2);
        int pr = Net::updateProgress();
        spr.drawRect(10, H / 2 + 6, W - 20, 10, p.dim);
        spr.fillRect(11, H / 2 + 7, (W - 22) * pr / 100, 8, p.green);
        spr.setTextColor(p.dim, p.bg);
        spr.drawString("Don't unplug", W / 2, H / 2 + 30, 1);
    }

    void render() {
        Palette p = pal();
        spr.fillSprite(p.bg);
        Shot::State s = Shot::state();
        if(Net::updating()) drawUpdating(p);
        else if(mode == M_CALIB) drawCalib(p);
        else if(mode == M_MENU || mode == M_EDIT) drawMenu(p);
        else if(s == Shot::RUNNING || s == Shot::RESULT) drawShot(p);
        else {
            switch(page) {
                case HOME: drawHome(p); break;
                case STATS: drawStats(p); break;
                case HISTORY: drawHistory(p); break;
                case SERVICE: drawService(p); break;
                case WIFI: drawWifi(p); break;
                default: break;
            }
        }
        drawToast(p);
        spr.pushSprite(0, 0);
    }

    void splash() {
        Palette p = pal();
        spr.fillSprite(TFT_BLACK);
        int size = min(W, H) - 8;
        int ox = (W - size) / 2, oy = max(0, (H - size) / 2 - 8);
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
        spr.setTextColor(p.dim, TFT_BLACK);
        spr.drawString("fw " FW_VERSION, W / 2, H - 1, 1);
        spr.pushSprite(0, 0);
    }

    // ---------- input ----------
    void openMenu() {
        refreshPresetItems();
        mode = M_MENU;
        menuIdx = 0;
        menuTop = 0;
        menuActivity = millis();
    }

    void closeMenu(bool save) {
        if(save) {
            Store::save();
            showToast("Saved");
        }
        Imu::setPumpHz(Store::s.pumpHz);
        mode = M_PAGE;
    }

    void applyItemSideEffects(const Item& it) {
        if(it.ptr == &Store::s.rotation || it.ptr == &Store::s.panel ||
           it.ptr == &Store::s.invert) {
            setupPanel();
        }
        if(it.ptr == &Store::s.preset) refreshPresetItems();
        if(it.ptr == &Store::s.pumpHz) Imu::setPumpHz(Store::s.pumpHz);
    }

    void handleMenuInput(int steps, Encoder::Event ev) {
        if(steps || ev != Encoder::NONE) menuActivity = millis();
        if(ev == Encoder::LONG_PRESS) { closeMenu(true); return; }
        if(mode == M_MENU) {
            if(steps) menuIdx = constrain(menuIdx + steps, 0, NUM_ITEMS - 1);
            if(ev == Encoder::PRESS) {
                const Item& it = items[menuIdx];
                if(it.type == T_ACTION) {
                    switch(it.action) {
                        case A_CALIB: calibStart(); break;
                        case A_WIFI:
                            Store::save();
                            Net::startSetupHotspot();
                            mode = M_PAGE; page = WIFI;
                            break;
                        case A_SAVE: closeMenu(true); break;
                        default: break;
                    }
                } else {
                    mode = M_EDIT;
                }
            }
        } else if(mode == M_EDIT) {
            const Item& it = items[menuIdx];
            if(steps) {
                float v = itemGet(it);
                if(it.type == T_ENUM) {
                    int n = (int)(it.maxV - it.minV) + 1;
                    int iv = ((int)v - (int)it.minV + steps) % n;
                    if(iv < 0) iv += n;
                    itemSet(it, it.minV + iv);
                } else {
                    int dir = steps > 0 ? 1 : -1;
                    for(int k = 0; k < abs(steps); k++) {
                        float st = it.ptr == &Store::s.vibThresh ? thresholdStep(v, dir) : it.step;
                        v += dir * st;
                        v = constrain(v, it.minV, it.maxV);
                    }
                    if(it.type == T_FLOAT) v = roundf(v * 100) / 100;
                    itemSet(it, v);
                }
                applyItemSideEffects(it);
            }
            if(ev == Encoder::PRESS) mode = M_MENU;
        }
        if(mode != M_CALIB && millis() - menuActivity > 60000) closeMenu(true);
    }

    void handleCalibInput(Encoder::Event ev) {
        if(ev == Encoder::LONG_PRESS) { mode = M_MENU; showToast("Cancelled"); return; }
        if(ev == Encoder::PRESS) {
            if(cal.phase == 3) {
                Store::s.vibThresh = cal.newThresh;
                Store::s.pumpRatioMin = cal.newRatio;
                Store::save();
                showToast("Threshold saved");
                mode = M_MENU;
                menuIdx = 0;
                menuActivity = millis();
            } else if(cal.phase == 4) {
                calibStart();
            }
        }
    }

    void handlePageInput(int steps, Encoder::Event ev) {
        Shot::State s = Shot::state();
        if(s == Shot::RESULT && (steps || ev == Encoder::PRESS)) {
            Shot::dismissResult();
            return;
        }
        if(s == Shot::RUNNING) return;   // don't change pages mid-shot
        if(ev == Encoder::LONG_PRESS) {
            if(mode == M_FOCUS && page == SERVICE) {
                Shot::serviceDone(focusIdx);
                showToast("Marked done");
                return;
            }
            openMenu();
            return;
        }
        if(mode == M_FOCUS) {
            int limit = page == HISTORY ? Shot::historyCount() - 1 : Shot::NUM_SERVICE - 1;
            if(steps) focusIdx = constrain(focusIdx + steps, 0, max(0, limit));
            if(ev == Encoder::PRESS) mode = M_PAGE;
            return;
        }
        if(steps) {
            int pg = ((int)page + steps) % NUM_PAGES;
            if(pg < 0) pg += NUM_PAGES;
            page = (Page)pg;
        }
        if(ev == Encoder::PRESS) {
            switch(page) {
                case HOME: {
                    Store::s.preset = (Store::s.preset + 1) % NUM_PRESETS;
                    Store::save();
                    char b[32];
                    snprintf(b, sizeof(b), "%s", Store::preset().name);
                    showToast(b);
                    break;
                }
                case STATS: {
                    Store::s.theme = (Store::s.theme + 1) % NUM_THEMES;
                    Store::save();
                    showToast(THEME_NAMES[Store::s.theme]);
                    break;
                }
                case HISTORY:
                case SERVICE:
                    focusIdx = 0;
                    mode = M_FOCUS;
                    break;
                case WIFI:
                    Net::startSetupHotspot();
                    break;
                default: break;
            }
        }
    }
}

namespace Ui {

void begin() {
    bootMs = millis();
    lastWake = millis();
    ledcAttach(PIN_TFT_BL, 5000, 8);
    setBacklight(0);
    setupPanel();
    refreshPresetItems();
    if(Store::s.splash) {
        splash();
        setBacklight(Store::s.brightness);
        uint32_t t0 = millis();
        while(millis() - t0 < SPLASH_MS) {
            if(Encoder::takeEvent() != Encoder::NONE || Encoder::takeSteps()) break;
            delay(20);
        }
    }
    setBacklight(Store::s.brightness);
}

void loop() {
    int steps = Encoder::takeSteps();
    Encoder::Event ev = Encoder::takeEvent();
    bool input = steps || ev != Encoder::NONE;

    if(input && asleep) {
        // first touch only wakes the screen
        asleep = false;
        lastWake = millis();
        steps = 0;
        ev = Encoder::NONE;
    }
    if(input) lastWake = millis();
    if(Shot::pumpActive()) lastWake = millis();

    switch(mode) {
        case M_MENU: case M_EDIT: handleMenuInput(steps, ev); break;
        case M_CALIB: handleCalibInput(ev); calibStep(); break;
        default: handlePageInput(steps, ev); break;
    }

    // warm-up finished -> phone notification once
    if(!readyNotified && Store::s.warmupMin > 0 && warmupLeftS() == 0) {
        readyNotified = true;
        if(Store::s.notifyReady) Net::notify("Machine ready", "Your E61 has warmed up. Time for coffee.");
    }

    // alert flash
    Shot::State s = Shot::state();
    bool alerting = s == Shot::RUNNING && Store::s.alertS > 0 && Shot::elapsedS() >= Store::s.alertS;
    if(alerting) {
        if(millis() - alertToggle > 250) {
            alertToggle = millis();
            alertInv = !alertInv;
            tft.invertDisplay(alertInv ^ (Store::s.invert != 0));
        }
    } else if(alertInv) {
        alertInv = false;
        tft.invertDisplay(Store::s.invert);
    }

    updateBacklight();

    static uint32_t lastFrame = 0;
    uint32_t frameMs = (s == Shot::RUNNING) ? 50 : 100;
    if(!asleep && (millis() - lastFrame >= frameMs || input)) {
        lastFrame = millis();
        render();
    }
}

bool calibrating() { return mode == M_CALIB; }

void wake() {
    lastWake = millis();
    asleep = false;
}

void applyDisplaySettings() {
    setupPanel();
    refreshPresetItems();
    Imu::setPumpHz(Store::s.pumpHz);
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
