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
#include "storage.h"
#include "looks.h"
#include "lookplay.h"
#include <TFT_eSPI.h>
#include <time.h>
#include <qrcode.h>
#include <LittleFS.h>
#include <Preferences.h>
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
    uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) {
        return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
    }
    constexpr uint32_t RGB(uint8_t r, uint8_t g, uint8_t b) { return ((uint32_t)r << 16) | ((uint32_t)g << 8) | b; }

    struct Palette {
        uint16_t bg, fg, dim, accent, green, orange, red, track, button, ink;
        bool oneColour;      // progress in the accent colour only (no zones)
        bool bar;            // progress bar under the digits instead of a ring
    };

    // ---------- themes ----------
    // One row per theme. To add a look, add a row here (colours as 0xRRGGBB):
    // it then shows up in Setup > Theme, on the web page and in the Home tap cycle.
    struct ThemeDef {
        const char* name;
        uint32_t bg, fg, dim, accent, green, orange, red, track, button, ink;
        uint8_t flags;       // 1 = one colour, 2 = bar
    };
    const ThemeDef THEMES[] = {
        {"Classic", RGB(0,0,0), RGB(255,255,255), RGB(140,140,140), RGB(0,200,255), RGB(0,220,80), RGB(255,150,0), RGB(255,40,40), RGB(45,45,45), RGB(60,60,70), RGB(0,0,0), 1},
        {"Zones",   RGB(0,0,0), RGB(255,255,255), RGB(140,140,140), RGB(0,200,255), RGB(0,220,80), RGB(255,150,0), RGB(255,40,40), RGB(45,45,45), RGB(60,60,70), RGB(0,0,0), 0},
        {"Digits",  RGB(0,0,0), RGB(255,255,255), RGB(140,140,140), RGB(0,200,255), RGB(0,220,80), RGB(255,150,0), RGB(255,40,40), RGB(45,45,45), RGB(60,60,70), RGB(0,0,0), 2},
        {"Night",   RGB(0,0,0), RGB(200,30,20), RGB(110,20,10), RGB(200,30,20), RGB(200,30,20), RGB(200,30,20), RGB(200,30,20), RGB(40,5,0), RGB(60,10,5), RGB(0,0,0), 0},
        {"Mono",    RGB(0,0,0), RGB(255,255,255), RGB(140,140,140), RGB(255,255,255), RGB(255,255,255), RGB(255,255,255), RGB(255,255,255), RGB(45,45,45), RGB(60,60,70), RGB(0,0,0), 0},
        // machine looks: Rocket (chrome and red), VBM (dark with copper)
        {"Rocket",  RGB(6,6,8), RGB(235,238,242), RGB(150,155,162), RGB(215,25,35), RGB(0,210,90), RGB(255,160,0), RGB(230,30,40), RGB(52,54,58), RGB(70,72,78), RGB(0,0,0), 0},
        {"VBM",     RGB(10,14,26), RGB(246,236,216), RGB(160,150,135), RGB(205,127,50), RGB(120,200,90), RGB(230,160,60), RGB(220,70,50), RGB(36,40,56), RGB(56,52,62), RGB(10,14,26), 0},
        {"Machine", 0,0,0,0,0,0,0,0,0,0, 0},   // Rocket or VBM, whichever machine this timer is set to
    };
    const int NUM_BUILTIN = sizeof(THEMES) / sizeof(THEMES[0]);
    const int THEME_MACHINE = NUM_BUILTIN - 1;
    // Extra themes from /themes.json (uploaded on the web page, no firmware
    // update needed). They come after the built-in ones, so saved choices of
    // built-in themes never move.
    const int MAX_EXTRA = 40;
    struct ExtraTheme { char name[16]; ThemeDef d; };
    ExtraTheme extra[MAX_EXTRA];
    int numExtra = 0;
    int NUM_THEMES = NUM_BUILTIN;
    const char* THEME_NAMES[NUM_BUILTIN + MAX_EXTRA];

    const ThemeDef& themeDef(int i) {
        if(i >= NUM_BUILTIN && i < NUM_BUILTIN + numExtra) return extra[i - NUM_BUILTIN].d;
        return THEMES[i < NUM_BUILTIN ? i : 1];
    }

    // tiny reader for the themes file: [{"name":"Brass","bg":"#101010",...,"flags":0}, ...]
    bool jsonField(const String& obj, const char* key, String& out) {
        String k = String("\"") + key + "\"";
        int i = obj.indexOf(k);
        if(i < 0) return false;
        i = obj.indexOf(':', i + k.length());
        if(i < 0) return false;
        i++;
        while(i < (int)obj.length() && obj[i] == ' ') i++;
        bool q = i < (int)obj.length() && obj[i] == '"';
        if(q) i++;
        int e = i;
        while(e < (int)obj.length() && (q ? obj[e] != '"' : (obj[e] != ',' && obj[e] != '}'))) e++;
        out = obj.substring(i, e);
        out.trim();
        return true;
    }

    bool parseColour(const String& v, uint32_t& c) {
        String h = v;
        if(h.startsWith("#")) h = h.substring(1);
        if(h.length() != 6) return false;
        for(char ch : h) if(!isxdigit((unsigned char)ch)) return false;
        c = strtoul(h.c_str(), nullptr, 16);
        return true;
    }

    // parses a themes file; with apply = false it only checks it. Returns the
    // number of themes, or -1 with why set.
    int parseThemes(const String& txt, bool apply, String& why) {
        static const char* KEYS[10] = {"bg", "fg", "dim", "accent", "green", "orange", "red", "track", "button", "ink"};
        int n = 0, pos = 0;
        ExtraTheme tmp;
        while(true) {
            int a = txt.indexOf('{', pos);
            if(a < 0) break;
            int b = txt.indexOf('}', a);
            if(b < 0) { why = "a { has no closing }"; return -1; }
            String obj = txt.substring(a, b + 1);
            pos = b + 1;
            if(n >= MAX_EXTRA) { why = "more than 40 themes"; return -1; }
            String v;
            if(!jsonField(obj, "name", v) || !v.length()) { why = "theme " + String(n + 1) + " has no name"; return -1; }
            memset(&tmp, 0, sizeof(tmp));
            strlcpy(tmp.name, v.c_str(), sizeof(tmp.name));
            uint32_t* dst[10] = {&tmp.d.bg, &tmp.d.fg, &tmp.d.dim, &tmp.d.accent, &tmp.d.green, &tmp.d.orange, &tmp.d.red, &tmp.d.track, &tmp.d.button, &tmp.d.ink};
            for(int k = 0; k < 10; k++) {
                if(!jsonField(obj, KEYS[k], v) || !parseColour(v, *dst[k])) {
                    why = String(tmp.name) + ": \"" + KEYS[k] + "\" needs a colour like \"#1A2B3C\"";
                    return -1;
                }
            }
            if(jsonField(obj, "flags", v)) tmp.d.flags = (uint8_t)constrain(v.toInt(), 0, 3);
            if(apply) { extra[n] = tmp; extra[n].d.name = extra[n].name; }
            n++;
        }
        if(apply) { numExtra = n; NUM_THEMES = NUM_BUILTIN + n; }
        return n;
    }

    void loadThemeFile() {
        numExtra = 0; NUM_THEMES = NUM_BUILTIN;
        File f = LittleFS.open("/themes.json", "r");
        if(!f) return;
        String txt = f.readString();
        f.close();
        String why;
        if(parseThemes(txt, true, why) < 0) { numExtra = 0; NUM_THEMES = NUM_BUILTIN; Serial.println("themes.json: " + why); }
        if(Store::s.theme >= NUM_THEMES) Store::s.theme = 1;
    }

    uint16_t c16(uint32_t c) { return rgb(c >> 16, (c >> 8) & 0xFF, c & 0xFF); }

    int themeIndex() {
        int t = Store::s.theme < NUM_THEMES ? Store::s.theme : 1;
        if(t == THEME_MACHINE) t = strncasecmp(Store::machineName(), "VBM", 3) == 0 ? 6 : 5;
        return t;
    }

    Palette pal() {
        const ThemeDef& d = themeDef(themeIndex());
        Palette p;
        p.bg = c16(d.bg); p.fg = c16(d.fg); p.dim = c16(d.dim); p.accent = c16(d.accent);
        p.green = c16(d.green); p.orange = c16(d.orange); p.red = c16(d.red);
        p.track = c16(d.track); p.button = c16(d.button); p.ink = c16(d.ink);
        p.oneColour = d.flags & 1;
        p.bar = d.flags & 2;
        if(Store::s.bigText) {           // high contrast on top of any theme
            p.bg = rgb(0, 0, 0); p.fg = rgb(255, 255, 255); p.dim = rgb(215, 215, 215);
            p.accent = rgb(255, 230, 0); p.track = rgb(90, 90, 90); p.button = rgb(40, 40, 40);
            p.ink = rgb(0, 0, 0);
        }
        return p;
    }

    uint16_t zoneIdxColor(const Palette& p, int z) {
        return z == 0 ? p.green : z == 1 ? p.orange : p.red;
    }

    // running shot: progress zones
    uint16_t zoneColor(const Palette& p, float t) {
        if(p.oneColour) return p.accent;   // Classic: one colour
        return zoneIdxColor(p, Store::zoneOf(t));
    }

    // finished shot: how close to the target it was
    uint16_t resultColor(const Palette& p, float t) {
        if(p.oneColour) return p.accent;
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
    enum Mode { M_PAGE, M_EDIT, M_CALIB, M_TOUCHCAL, M_METER, M_COOL, M_BF, M_DETAIL, M_WIZ, M_LOCK };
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
    bool preBeeped = false;

    // +/- auto repeat
    int repeatDir = 0;
    uint32_t repeatNext = 0;

    void showToast(const char* msg, uint32_t ms = 2000) {
        strlcpy(toast, msg, sizeof(toast));
        toastUntil = millis() + ms;
    }

    // ---------- auto-calibration wizard (vibration) ----------
    // quiet 6 s -> grinder (optional) -> three pump runs -> result
    enum CalPhase { CP_QUIET, CP_GRIND_WAIT, CP_GRIND, CP_PUMP_WAIT, CP_PUMP, CP_PUMP_STOP, CP_DONE, CP_FAIL };
    struct Calib {
        int phase;
        uint32_t phaseStart;
        uint32_t seq;
        float noiseMax;
        float grindMax, grindRatioSum; int grindN;
        int run;                    // pump run 0..2
        float pumpSum, ratioSum; int pumpN;
        float runLvl[3], runRatio[3];
        uint32_t quietSince;
        float newThresh, newRatio;
        uint8_t newFilter;
        float spread;               // how much the three runs differ (0.1 = 10 %)
        const char* why;
    } cal;

    void calibStart() {
        memset(&cal, 0, sizeof(cal));
        cal.phaseStart = millis();
        mode = M_CALIB;
    }

    void calPhase(int ph) { cal.phase = ph; cal.phaseStart = millis(); cal.quietSince = 0; }

    float calTrigger() { return max(cal.noiseMax * 3.0f, 0.03f); }

    void calibFinish() {
        float pmin = 1e9, pmax = 0, psum = 0, rsum = 0;
        for(int i = 0; i < 3; i++) {
            pmin = min(pmin, cal.runLvl[i]); pmax = max(pmax, cal.runLvl[i]);
            psum += cal.runLvl[i]; rsum += cal.runRatio[i];
        }
        float pavg = psum / 3, ravg = rsum / 3;
        cal.spread = pavg > 0 ? (pmax - pmin) / pavg : 1;
        float noise = cal.noiseMax;
        if(pmin < noise * 2.0f) { cal.why = "Pump not much louder than quiet"; calPhase(CP_FAIL); Extras::beep(Extras::B_ERROR); return; }
        // 30 % of the way from the quiet level to the weakest pump run
        float th = noise + 0.3f * (pmin - noise);
        th = max(th, noise * 1.5f);
        cal.newFilter = Store::s.pumpFilter;
        cal.newRatio = constrain(ravg * 0.5f, 0.05f, 0.9f);
        if(cal.grindN) {
            float g = cal.grindMax;
            float gr = cal.grindRatioSum / cal.grindN;
            if(g > th * 0.8f) {
                if(pmin > g * 1.3f) {
                    th = g + 0.3f * (pmin - g);        // above the grinder, below the pump
                } else {
                    // as loud as the pump: tell them apart by the 50 Hz hum
                    cal.newFilter = 1;
                    cal.newRatio = constrain((gr + ravg) / 2, 0.05f, 0.9f);
                    if(ravg < gr * 1.3f) cal.why = "Grinder looks like the pump: move the sensor";
                }
            }
        }
        cal.newThresh = max(th, 0.02f);
        calPhase(CP_DONE);
        Extras::beep(Extras::B_SAVED);
    }

    void calibStep() {
        VibWindow w;
        if(!Imu::latest(w, cal.seq)) return;
        uint32_t t = millis() - cal.phaseStart;
        switch(cal.phase) {
            case CP_QUIET:
                if(t > 1000 && w.level > cal.noiseMax) cal.noiseMax = w.level;   // let hands settle
                if(t > 6000) calPhase(CP_GRIND_WAIT);
                break;
            case CP_GRIND_WAIT:
                if(w.level > calTrigger()) calPhase(CP_GRIND);
                else if(t > 30000) calPhase(CP_PUMP_WAIT);     // no grinder: carry on
                break;
            case CP_GRIND:
                if(w.level > cal.grindMax) cal.grindMax = w.level;
                cal.grindRatioSum += w.pumpRatio; cal.grindN++;
                if(t > 4000) { Extras::beep(Extras::B_CLICK); calPhase(CP_PUMP_STOP); }
                break;
            case CP_PUMP_WAIT:
                if(w.level > calTrigger() && (!cal.grindN || w.level > cal.grindMax * 0.5f || t > 3000)) calPhase(CP_PUMP);
                else if(t > 45000) { cal.why = "No pump seen"; calPhase(CP_FAIL); Extras::beep(Extras::B_ERROR); }
                break;
            case CP_PUMP:
                if(t > 500) { cal.pumpSum += w.level; cal.ratioSum += w.pumpRatio; cal.pumpN++; }
                if(t > 4500) {
                    cal.runLvl[cal.run] = cal.pumpN ? cal.pumpSum / cal.pumpN : 0;
                    cal.runRatio[cal.run] = cal.pumpN ? cal.ratioSum / cal.pumpN : 0;
                    cal.pumpSum = cal.ratioSum = 0; cal.pumpN = 0;
                    cal.run++;
                    Extras::beep(Extras::B_CLICK);
                    if(cal.run >= 3) calibFinish();
                    else calPhase(CP_PUMP_STOP);
                }
                break;
            case CP_PUMP_STOP:
                // wait until it is quiet again for 1.5 s
                if(w.level < calTrigger()) {
                    if(!cal.quietSince) cal.quietSince = millis();
                    if(millis() - cal.quietSince > 1500) calPhase(CP_PUMP_WAIT);
                } else cal.quietSince = 0;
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
    enum ItemType { T_FLOAT, T_U8, T_U16, T_ENUM, T_ACTION, T_DG };
    enum Action { A_NONE, A_CALIB, A_TOUCHCAL, A_WIFI, A_BEEP, A_RESTART, A_METER, A_CLEARDRIFT, A_WIZARD, A_LOCK };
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
    const char* SHOW_NAMES[] = {"Basic", "All (advanced)"};
    const char* FACE_NAMES[] = {"Ring", "E61 gauge", "Minimal"};
    const char* IDLE_NAMES[] = {"Off", "Clock", "Logo"};
    const char* presetNames[NUM_PRESETS];
    const char* profileNames[NUM_PROFILES];
    char bagLabel[NUM_BAGS + 1][24];
    const char* bagNames[NUM_BAGS + 1];
    const char* lookNames[Looks::MAX + 1];   // Setup > Look: the ticked look files
    uint16_t lookNums[Looks::MAX + 1];
    uint8_t uiLook = 0;            // 0 = the built-in shot face
    uint8_t uiProfile = 0;         // edited copy: switching runs Store::switchProfile
    uint8_t uiBag = 0;             // 0 = none, 1.. = bag

    Item items[] = {
        {"Show", T_ENUM, &Store::s.setupAdvanced, 0, 1, 1, SHOW_NAMES, 2, A_NONE, ""},
        {"Machine", T_ENUM, &uiProfile, 0, NUM_PROFILES - 1, 1, profileNames, NUM_PROFILES, A_NONE, ""},
        {"Auto-calibrate", T_ACTION, nullptr, 0, 0, 0, nullptr, 0, A_CALIB, ""},
        {"Signal meter", T_ACTION, nullptr, 0, 0, 0, nullptr, 0, A_METER, ""},
        {"Recipe", T_ENUM, &Store::s.preset, 0, NUM_PRESETS - 1, 1, presetNames, NUM_PRESETS, A_NONE, ""},
        {"Target time", T_U8, nullptr, 10, 60, 1, nullptr, 0, A_NONE, " s"},
        {"Bean bag", T_ENUM, &uiBag, 0, NUM_BAGS, 1, bagNames, NUM_BAGS + 1, A_NONE, ""},
        {"Look", T_ENUM, &uiLook, 0, 0, 1, lookNames, 1, A_NONE, ""},
        {"Shot face", T_ENUM, &Store::s.shotFace, 0, 2, 1, FACE_NAMES, 3, A_NONE, ""},
        {"Theme", T_ENUM, &Store::s.theme, 0, (float)(NUM_BUILTIN - 1), 1, THEME_NAMES, NUM_BUILTIN, A_NONE, ""},
        {"Huge digits", T_ENUM, &Store::s.digitSize, 0, 1, 1, OFFON, 2, A_NONE, ""},
        {"Count down", T_ENUM, &Store::s.countdown, 0, 1, 1, OFFON, 2, A_NONE, ""},
        {"Beep before", T_U8, &Store::s.preBeepS, 0, 10, 1, nullptr, 0, A_NONE, " s"},
        {"Beeps", T_ENUM, &Store::s.beep, 0, 2, 1, BEEP_NAMES, 3, A_NONE, ""},
        {"Brightness", T_U8, &Store::s.brightness, 5, 100, 5, nullptr, 0, A_NONE, " %"},
        {"Wi-Fi setup", T_ACTION, nullptr, 0, 0, 0, nullptr, 0, A_WIFI, ""},
        // ---- advanced ----
        {"Threshold", T_FLOAT, &Store::s.vibThresh, 0.02f, 20.0f, 0, nullptr, 0, A_NONE, ""},
        {"Stop at", T_U8, &Store::s.stopPct, 30, 100, 5, nullptr, 0, A_NONE, " %"},
        {"Pump filter", T_ENUM, &Store::s.pumpFilter, 0, 1, 1, OFFON, 2, A_NONE, ""},
        {"Filter min", T_FLOAT, &Store::s.pumpRatioMin, 0.05f, 0.9f, 0.05f, nullptr, 0, A_NONE, ""},
        {"Start delay", T_U16, &Store::s.startDebounceMs, 0, 5000, 250, nullptr, 0, A_NONE, " ms"},
        {"Stop delay", T_U16, &Store::s.stopDelayMs, 250, 5000, 250, nullptr, 0, A_NONE, " ms"},
        {"Flush under", T_U8, &Store::s.flushUnderS, 0, 30, 1, nullptr, 0, A_NONE, " s"},
        {"Refill over", T_U8, &Store::s.maxShotS, 0, 120, 5, nullptr, 0, A_NONE, " s"},
        {"Learn refills", T_ENUM, &Store::s.learnRefill, 0, 1, 1, OFFON, 2, A_NONE, ""},
        {"Drift warning", T_ENUM, &Store::s.driftWarn, 0, 1, 1, OFFON, 2, A_NONE, ""},
        {"Reset drift", T_ACTION, nullptr, 0, 0, 0, nullptr, 0, A_CLEARDRIFT, ""},
        {"Alert at", T_U8, &Store::s.alertS, 0, 60, 1, nullptr, 0, A_NONE, " s"},
        {"Keep result", T_U8, &Store::s.resultHoldS, 0, 120, 5, nullptr, 0, A_NONE, " s"},
        {"Green until", T_U8, nullptr, 0, 60, 1, nullptr, 0, A_NONE, " s"},
        {"Orange until", T_U8, nullptr, 0, 60, 1, nullptr, 0, A_NONE, " s"},
        {"Zone style", T_ENUM, &Store::s.zoneStyle, 0, 1, 1, ZONE_NAMES, 2, A_NONE, ""},
        {"Zone window", T_U8, &Store::s.zoneWindowS, 1, 10, 1, nullptr, 0, A_NONE, " s"},
        {"Cool flush", T_U8, &Store::s.coolFlushS, 1, 30, 1, nullptr, 0, A_NONE, " s"},
        {"Backflush cycles", T_U8, &Store::s.bfCycles, 1, 10, 1, nullptr, 0, A_NONE, ""},
        {"Backflush on", T_U8, &Store::s.bfOnS, 3, 30, 1, nullptr, 0, A_NONE, " s"},
        {"Backflush off", T_U8, &Store::s.bfOffS, 3, 30, 1, nullptr, 0, A_NONE, " s"},
        {"Flash at target", T_ENUM, &Store::s.targetFlash, 0, 1, 1, OFFON, 2, A_NONE, ""},
        {"Last shot time", T_ENUM, &Store::s.showLast, 0, 1, 1, OFFON, 2, A_NONE, ""},
        {"Best shot graph", T_ENUM, &Store::s.showBest, 0, 1, 1, OFFON, 2, A_NONE, ""},
        {"High contrast", T_ENUM, &Store::s.bigText, 0, 1, 1, OFFON, 2, A_NONE, ""},
        {"Home clock", T_ENUM, &Store::s.homeClock, 0, 1, 1, OFFON, 2, A_NONE, ""},
        {"Home last shot", T_ENUM, &Store::s.homeLast, 0, 1, 1, OFFON, 2, A_NONE, ""},
        {"Home beans", T_ENUM, &Store::s.homeBeans, 0, 1, 1, OFFON, 2, A_NONE, ""},
        {"Home buttons", T_ENUM, &Store::s.homeButtons, 0, 1, 1, OFFON, 2, A_NONE, ""},
        {"Home status", T_ENUM, &Store::s.homeStatus, 0, 1, 1, OFFON, 2, A_NONE, ""},
        {"Idle screen", T_ENUM, &Store::s.idleMode, 0, 2, 1, IDLE_NAMES, 3, A_NONE, ""},
        {"Idle after", T_U8, &Store::s.idleMin, 1, 60, 1, nullptr, 0, A_NONE, " min"},
        {"Wipe lock", T_U8, &Store::s.wipeLockS, 10, 120, 5, nullptr, 0, A_NONE, " s"},
        {"Lock to wipe", T_ACTION, nullptr, 0, 0, 0, nullptr, 0, A_LOCK, ""},
        {"Walkthrough", T_ACTION, nullptr, 0, 0, 0, nullptr, 0, A_WIZARD, ""},
        {"Test beep", T_ACTION, nullptr, 0, 0, 0, nullptr, 0, A_BEEP, ""},
        {"Status LED", T_ENUM, &Store::s.led, 0, 1, 1, OFFON, 2, A_NONE, ""},
        {"LED brightness", T_U8, &Store::s.ledBright, 5, 100, 5, nullptr, 0, A_NONE, " %"},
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
        {"microSD log", T_ENUM, &Store::s.sdLog, 0, 1, 1, OFFON, 2, A_NONE, ""},
        {"Restart", T_ACTION, nullptr, 0, 0, 0, nullptr, 0, A_RESTART, ""},
    };
    const int NUM_ITEMS = sizeof(items) / sizeof(items[0]);
    const int NUM_BASIC = 16;           // the first rows above = Basic view
    int IDX_TARGET = -1, IDX_GREEN = -1, IDX_ORANGE = -1;
    int nVisible() { return Store::s.setupAdvanced ? NUM_ITEMS : NUM_BASIC; }

    // value being edited: a Setup row, or a one-off (weight of a shot)
    uint16_t yieldScratch = 0;
    Item yieldItem = {"Weight in cup", T_DG, &yieldScratch, 0, 1500, 5, nullptr, 0, A_NONE, " g"};
    Item* editExtra = nullptr;          // non-null: editing this instead of items[menuIdx]
    int editRecord = -1;                // record the weight goes to
    Item& curItem() { return editExtra ? *editExtra : items[menuIdx]; }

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
        for(int i = 0; i < NUM_THEMES; i++) THEME_NAMES[i] = themeDef(i).name;
        {
            int ti = itemIndex("Theme");
            if(ti >= 0) { items[ti].maxV = NUM_THEMES - 1; items[ti].nLabels = NUM_THEMES; }
        }
        {
            // a look that was deleted or unticked falls back to the shot face
            int k = 1;
            lookNames[0] = "Shot face";
            lookNums[0] = 0;
            uiLook = 0;
            for(int i = 0; i < Looks::count(); i++) {
                const Looks::Entry& e = Looks::at(i);
                if(!e.on) continue;
                if(e.num == Store::s.look) uiLook = k;
                lookNames[k] = e.name;
                lookNums[k++] = e.num;
            }
            Item& it = items[itemIndex("Look")];
            it.maxV = k - 1;
            it.nLabels = k;
        }
        for(int i = 0; i < NUM_PRESETS; i++) presetNames[i] = Store::s.presets[i].name;
        for(int i = 0; i < NUM_PROFILES; i++) profileNames[i] = Store::s.prof[i].name;
        uiProfile = Store::s.profile;
        strlcpy(bagLabel[0], "None", sizeof(bagLabel[0]));
        bagNames[0] = bagLabel[0];
        for(int i = 0; i < NUM_BAGS; i++) {
            const Bag& b = Store::s.bags[i];
            strlcpy(bagLabel[i + 1], b.name[0] ? b.name : "(empty)", sizeof(bagLabel[i + 1]));
            bagNames[i + 1] = bagLabel[i + 1];
        }
        uiBag = Store::s.activeBag < NUM_BAGS ? Store::s.activeBag + 1 : 0;
        Preset& p = Store::s.presets[Store::s.preset < NUM_PRESETS ? Store::s.preset : 0];
        items[IDX_TARGET].ptr = &p.targetS;
        items[IDX_GREEN].ptr = &p.greenEndS;
        items[IDX_ORANGE].ptr = &p.orangeEndS;
    }

    float itemGet(const Item& it) {
        switch(it.type) {
            case T_FLOAT: return *(float*)it.ptr;
            case T_U8: case T_ENUM: return *(uint8_t*)it.ptr;
            case T_U16: case T_DG: return *(uint16_t*)it.ptr;
            default: return 0;
        }
    }

    void itemSet(const Item& it, float v) {
        v = constrain(v, it.minV, it.maxV);
        switch(it.type) {
            case T_FLOAT: *(float*)it.ptr = v; break;
            case T_U8: case T_ENUM: *(uint8_t*)it.ptr = (uint8_t)lroundf(v); break;
            case T_U16: case T_DG: *(uint16_t*)it.ptr = (uint16_t)lroundf(v); break;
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
            case T_DG:
                if(itemGet(it) == 0) return "not weighed";
                snprintf(b, sizeof(b), "%.1f g", itemGet(it) / 10.0f);
                return b;
            default:
                if(it.ptr == &Store::s.preBeepS && Store::s.preBeepS == 0) return "Off";
                if(it.ptr == &Store::s.resultHoldS && Store::s.resultHoldS == 0) return "Until tap";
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
        bool busy = s == Shot::RUNNING || s == Shot::ARMING || s == Shot::RESULT || mode != M_PAGE;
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

    // best earlier shot of this recipe on this machine, drawn behind the live graph
    uint16_t bestLvl[SHOT_MAX_S * 10];
    uint8_t bestRat[SHOT_MAX_S * 10];
    int bestN = 0;
    float bestS = 0;

    void loadBest() {
        bestN = 0; bestS = 0;
        if(!Store::s.showBest) return;
        int bi = -1, bscore = -1;
        for(int i = 0; i < Shot::historyCount(); i++) {
            ShotRecord r;
            if(!Shot::history(i, r) || r.flush || !r.traceId || r.score > 100) continue;
            if(r.preset != Store::s.preset || r.profile != Store::s.profile) continue;
            int sc = r.score + (r.taste == 2 ? 15 : 0);     // a "Good" taste counts extra
            if(sc > bscore) { bscore = sc; bi = i; }
        }
        if(bi < 0) return;
        ShotRecord r;
        Shot::history(bi, r);
        if(Storage::readRun(r.traceId, bestLvl, bestRat, bestN, SHOT_MAX_S * 10)) bestS = r.durationDs / 10.0f;
        else bestN = 0;
    }

    void drawGraph(int x, int y, int w, int h, const Palette& p) {
        spr.drawRect(x, y, w, h, p.track);
        int n = Shot::traceLen();
        const uint8_t* tr = Shot::trace();
        // threshold line at 1/4 of full scale (scale = 4x threshold)
        int ty = y + h - 1 - (h - 2) / 4;
        for(int xx = x + 1; xx < x + w - 1; xx += 3) spr.drawPixel(xx, ty, p.dim);
        int cols = w - 2;
        int span = max(n, cols);
        if(bestN > 1) {
            float full = Store::s.vibThresh * 4;
            int prevY = -1;
            for(int i = 0; i < cols; i++) {
                int idx = (int)((long)i * span / cols);
                if(idx >= bestN) break;
                int v = (int)constrain(bestLvl[idx] / 100.0f / full * (h - 2), 0.0f, (float)(h - 2));
                int yy = y + h - 1 - v;
                if(prevY >= 0) spr.drawLine(x + i, prevY, x + 1 + i, yy, p.dim);
                prevY = yy;
            }
        }
        if(n < 2) return;
        for(int i = 0; i < cols; i++) {
            int idx = (int)((long)i * span / cols);
            if(idx >= n) break;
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
    Rect R_STOP = {236, 196, 80, 40};
    Rect R_STOP_BIG = {240, 4, 76, 40};
    int confirmDelete = -1;          // record index waiting for a second tap

    // what the big number shows: elapsed, or seconds left in countdown mode
    void timeText(float t, int target, char* big, size_t nb, char* small, size_t ns) {
        if(Store::s.countdown && target && Shot::state() != Shot::RESULT) {
            float left = target - t;
            if(left > 0) {
                snprintf(big, nb, "%d", (int)ceilf(left));
                snprintf(small, ns, "to go");
            } else {
                snprintf(big, nb, "+%d", (int)(-left));
                snprintf(small, ns, "over");
            }
            return;
        }
        int whole = (int)t;
        snprintf(big, nb, "%d", whole);
        snprintf(small, ns, ".%d s", (int)((t - whole) * 10) % 10);
    }

    uint32_t flashUntil = 0;         // whole-screen flash at the target

    // pre-infusion (pump on to first drip) and extraction (first drip on), from the drip tap
    void phaseText(float t, char* b, size_t nb) {
        float d = Shot::dripS();
        if(d > 0) snprintf(b, nb, "pre %.1f  ext %.1f", d, max(0.0f, t - d));
        else snprintf(b, nb, "%s", Shot::manual() ? "manual: tap Stop" : "tap = first drip");
    }

    // right-hand panel of the ring and gauge faces
    void drawShotPanel(const Palette& p, float t) {
        const Preset& pr = Store::preset();
        char b[40];
        const int ix = 236, iw = W - ix - 4;
        spr.setTextDatum(TL_DATUM);
        spr.setTextColor(p.fg, p.bg);
        spr.drawString(pr.name, ix, 4, 2);
        spr.setTextColor(p.dim, p.bg);
        snprintf(b, sizeof(b), "target %ds", pr.targetS);
        spr.drawString(b, ix, 20, 2);
        ShotRecord last;
        if(Store::s.showLast && lastRealShot(last)) {
            snprintf(b, sizeof(b), "last %.1fs", last.durationDs / 10.0f);
            spr.drawString(b, ix, 36, 2);
        }
        drawGraph(ix, 56, iw, 92, p);
        if(bestN > 1) {
            snprintf(b, sizeof(b), "grey: best %.0fs", bestS);
            spr.drawString(b, ix, 150, 1);
        }
        phaseText(t, b, sizeof(b));
        spr.setTextColor(Shot::dripS() > 0 ? p.accent : p.dim, p.bg);
        spr.drawString(b, ix, 164, 1);
        if(Shot::state() == Shot::ARMING) {
            spr.setTextColor(p.dim, p.bg);
            spr.drawString("starting...", ix, 178, 1);
        }
        button(R_STOP, "Stop", p.button, p.fg, 4);
    }

    // point on a gauge arc: angle clockwise from 6 o'clock (TFT_eSPI arcs)
    void gaugePt(int cx, int cy, float r, float a, int& x, int& y) {
        float rad = a * DEG_TO_RAD;
        x = cx - (int)lroundf(sinf(rad) * r);
        y = cy + (int)lroundf(cosf(rad) * r);
    }

    void drawGauge(const Palette& p, float t) {
        const Preset& pr = Store::preset();
        const int cx = 116, cy = 116, r = 110;
        int maxS = max(30, (int)((pr.targetS * 1.5f + 4) / 5) * 5);
        auto ang = [&](float v) { return 45.0f + 270.0f * constrain(v / maxS, 0.0f, 1.0f); };
        // bezel and face
        spr.fillCircle(cx, cy, r, p.track);
        spr.fillCircle(cx, cy, r - 5, p.bg);
        // colour band
        for(int sec = 0; sec < maxS; sec++) {
            uint16_t c = p.oneColour ? p.accent : zoneIdxColor(p, Store::zoneOf(sec + 0.5f));
            spr.drawArc(cx, cy, r - 8, r - 16, (uint32_t)ang(sec), (uint32_t)ang(sec + 1), c, p.bg, false);
        }
        // ticks and numbers
        spr.setTextDatum(MC_DATUM);
        spr.setTextColor(p.fg, p.bg);
        for(int sec = 0; sec <= maxS; sec++) {
            bool major = sec % 5 == 0;
            if(!major && maxS > 45) continue;
            int x0, y0, x1, y1;
            gaugePt(cx, cy, r - 18, ang(sec), x0, y0);
            gaugePt(cx, cy, r - (major ? 30 : 24), ang(sec), x1, y1);
            spr.drawWideLine(x0, y0, x1, y1, major ? 3 : 1, p.fg, p.bg);
            if(major && sec % 10 == 0) {
                int xn, yn;
                gaugePt(cx, cy, r - 44, ang(sec), xn, yn);
                spr.drawNumber(sec, xn, yn, 2);
            }
        }
        // target mark
        if(pr.targetS) {
            int x0, y0, x1, y1;
            gaugePt(cx, cy, r - 6, ang(pr.targetS), x0, y0);
            gaugePt(cx, cy, r - 20, ang(pr.targetS), x1, y1);
            spr.drawWideLine(x0, y0, x1, y1, 4, p.accent, p.bg);
        }
        // digital read-out and label
        char big[12], small[12];
        timeText(t, pr.targetS, big, sizeof(big), small, sizeof(small));
        spr.setTextColor(p.fg, p.bg);
        spr.drawString(big, cx, cy + 52, 6);
        spr.setTextColor(p.dim, p.bg);
        spr.drawString("SHOT  s", cx, cy - 40, 2);
        // needle
        int nx, ny, tx, ty;
        gaugePt(cx, cy, r - 14, ang(t), nx, ny);
        gaugePt(cx, cy, 16, ang(t) + 180, tx, ty);
        spr.drawWedgeLine(tx, ty, nx, ny, 5, 1, p.red, p.bg);
        spr.fillCircle(cx, cy, 9, p.dim);
        spr.fillCircle(cx, cy, 4, p.bg);
    }

    void drawShot(const Palette& p) {
        float t = Shot::elapsedS();
        const Preset& pr = Store::preset();
        uint16_t col = zoneColor(p, t);
        float frac = pr.targetS ? t / pr.targetS : 0;
        char big[12], small[12], b[40];
        timeText(t, pr.targetS, big, sizeof(big), small, sizeof(small));

        // flash at the target: whole screen in the zone colour, twice a second
        if((int32_t)(millis() - flashUntil) < 0 && (millis() / 250) % 2 == 0) {
            spr.fillSprite(col);
            spr.setTextDatum(MC_DATUM);
            spr.setTextColor(p.ink, col);
            spr.setTextSize(3);
            spr.drawString(big, W / 2, H / 2, 7);
            spr.setTextSize(1);
            return;
        }

        if(Store::s.shotFace == 2) {
            // minimal: only the seconds. Tap = first drip, hold = stop
            spr.setTextDatum(MC_DATUM);
            spr.setTextColor(p.oneColour ? p.fg : col, p.bg);
            spr.setTextSize(3);
            spr.drawString(big, W / 2, H / 2, 7);
            spr.setTextSize(1);
            return;
        }
        if(Store::s.shotFace == 1) {
            drawGauge(p, t);
            drawShotPanel(p, t);
            return;
        }
        if(Store::s.digitSize) {
            // huge digits for reading across the kitchen: number fills the screen
            spr.setTextDatum(MC_DATUM);
            spr.setTextColor(p.oneColour ? p.fg : col, p.bg);
            spr.setTextSize(3);
            spr.drawString(big, W / 2 - 10, 104, 7);   // ~144 px tall
            spr.setTextSize(1);
            spr.setTextColor(p.dim, p.bg);
            spr.drawString(small, W / 2, 196, 4);
            spr.fillRect(8, 222, W - 16, 12, p.track);
            spr.fillRect(8, 222, (int)((W - 16) * constrain(frac, 0.0f, 1.0f)), 12, col);
            button(R_STOP_BIG, "Stop", p.button, p.fg);
            spr.setTextDatum(TL_DATUM);
            phaseText(t, b, sizeof(b));
            spr.setTextColor(Shot::dripS() > 0 ? p.accent : p.dim, p.bg);
            spr.drawString(b, 6, 6, 2);
            ShotRecord last;
            if(Store::s.showLast && lastRealShot(last)) {
                snprintf(b, sizeof(b), "last %.1fs", last.durationDs / 10.0f);
                spr.setTextColor(p.dim, p.bg);
                spr.drawString(b, 6, 24, 2);
            }
            return;
        }
        // ring face: fills towards the target, a tick marks the target, a
        // second thin ring shows time past the target
        const int cx = 114, cy = 120, r = 112;
        if(p.bar) {
            spr.fillRect(8, 214, 212, 10, p.track);
            spr.fillRect(8, 214, (int)(212 * constrain(frac, 0.0f, 1.0f)), 10, col);
        } else {
            drawRing(cx, cy, r, 16, frac, col, p);
            if(frac > 1) drawRing(cx, cy, r - 19, 4, frac - 1, p.red, p);
            spr.fillRect(cx - 2, cy - r - 1, 4, 20, p.fg);     // target at 12 o'clock
        }
        spr.setTextDatum(MC_DATUM);
        spr.setTextColor(p.bar ? col : p.fg, p.bg);
        spr.setTextSize(2);
        spr.drawString(big, cx, cy - 8, 7);       // 7-segment digits, ~96 px tall
        spr.setTextSize(1);
        spr.setTextColor(p.dim, p.bg);
        spr.drawString(small, cx, cy + 56, 4);
        drawShotPanel(p, t);
    }

    // ---------- shot details (result screen and log) ----------
    uint16_t dLvl[SHOT_MAX_S * 10];
    uint8_t dRat[SHOT_MAX_S * 10];
    int dN = 0;
    int detailIdx = 0;               // record shown in M_DETAIL
    Rect R_D_WEIGHT = {216, 4, 100, 42};
    Rect R_D_KIND = {216, 52, 100, 42};
    Rect R_D_DEL = {216, 100, 100, 42};
    Rect R_D_CLOSE = {216, 196, 100, 40};
    Rect R_D_TASTE[3] = {{4, 196, 68, 40}, {76, 196, 68, 40}, {148, 196, 64, 40}};
    const char* TASTE_LABEL[3] = {"Sour", "Good", "Bitter"};

    // vibration recording with threshold, target and first-drip marks
    void drawRecording(int x, int y, int w, int h, const uint16_t* lvl, int n, const ShotRecord& r, const Palette& p) {
        spr.drawRect(x, y, w, h, p.track);
        if(n < 2) {
            spr.setTextDatum(MC_DATUM);
            spr.setTextColor(p.dim, p.bg);
            spr.drawString("no recording", x + w / 2, y + h / 2, 2);
            return;
        }
        float top = Store::s.vibThresh * 3;
        for(int i = 0; i < n; i++) top = max(top, lvl[i] / 100.0f);
        int cols = w - 2;
        auto yOf = [&](float v) { return y + h - 1 - (int)((h - 2) * constrain(v / top, 0.0f, 1.0f)); };
        int ty = yOf(Store::s.vibThresh);
        for(int xx = x + 1; xx < x + w - 1; xx += 3) spr.drawPixel(xx, ty, p.dim);
        int prevY = -1;
        for(int i = 0; i < cols; i++) {
            int a = (long)i * n / cols, bnd = max(a + 1, (int)((long)(i + 1) * n / cols));
            float m = 0;
            for(int k = a; k < bnd && k < n; k++) m = max(m, lvl[k] / 100.0f);
            int yy = yOf(m);
            spr.drawFastVLine(x + 1 + i, yy, y + h - 1 - yy, p.button);
            if(prevY >= 0) spr.drawLine(x + i, prevY, x + 1 + i, yy, p.accent);
            prevY = yy;
        }
        auto mark = [&](float s, uint16_t c) {
            int idx = (int)(s * 10);
            if(idx <= 0 || idx >= n) return;
            int xx = x + 1 + (long)idx * cols / n;
            spr.drawFastVLine(xx, y + 1, h - 2, c);
        };
        if(r.targetS) mark(r.targetS, p.orange);
        if(r.dripDs) mark(r.dripDs / 10.0f, p.green);
    }

    void drawDetail(const Palette& p, const ShotRecord& r, const uint16_t* lvl, int n, bool live) {
        char b[48];
        float t = r.durationDs / 10.0f;
        bool fl = r.flush;
        uint16_t col = fl ? p.dim : (r.targetS ? zoneIdxColor(p, fabsf(t - r.targetS) <= max(1, (int)Store::s.zoneWindowS) ? 0 :
                       fabsf(t - r.targetS) <= 2 * max(1, (int)Store::s.zoneWindowS) ? 1 : 2) : p.fg);
        if(p.oneColour && !fl) col = p.accent;
        if(Store::s.zoneStyle == 1 && !fl && !p.oneColour) col = resultColor(p, t);
        spr.setTextDatum(TL_DATUM);
        spr.setTextColor(col, p.bg);
        snprintf(b, sizeof(b), "%d", (int)t);
        spr.drawString(b, 6, 4, 7);
        int wx = 6 + spr.textWidth(b, 7);
        snprintf(b, sizeof(b), ".%d s", r.durationDs % 10);
        spr.drawString(b, wx + 2, 28, 4);
        spr.setTextColor(p.dim, p.bg);
        if(fl) {
            spr.drawString(live ? Shot::lastKind() : (r.flags & REC_REFILL ? "Refill" : "Flush"), 120, 6, 4);
        } else {
            snprintf(b, sizeof(b), "score %d", r.score);
            spr.setTextColor(p.fg, p.bg);
            spr.drawString(b, 120, 4, 4);
            spr.setTextColor(p.dim, p.bg);
            snprintf(b, sizeof(b), "steady %d%%", r.steadiness);
            spr.drawString(b, 120, 32, 2);
        }
        int y = 58;
        spr.setTextColor(p.dim, p.bg);
        if(!fl) {
            if(r.dripDs) {
                snprintf(b, sizeof(b), "pre-infusion %.1f s, extraction %.1f s", r.dripDs / 10.0f,
                         max(0, (int)r.durationDs - (int)r.dripDs) / 10.0f);
                spr.drawString(b, 6, y, 2); y += 16;
            }
            if(r.yieldDg) {
                snprintf(b, sizeof(b), "%.1f g in  %.1f g out  1:%.1f", r.doseDg / 10.0f, r.yieldDg / 10.0f,
                         r.doseDg ? (float)r.yieldDg / r.doseDg : 0);
            } else {
                snprintf(b, sizeof(b), "%.1f g in, target %d s", r.doseDg / 10.0f, r.targetS);
            }
            spr.drawString(b, 6, y, 2); y += 16;
            if(r.bean[0]) {
                if(r.roastDays >= 0) snprintf(b, sizeof(b), "%.18s  %dd off roast", r.bean, r.roastDays);
                else snprintf(b, sizeof(b), "%.24s", r.bean);
                spr.drawString(b, 6, y, 2); y += 16;
            }
            spr.setTextColor(p.accent, p.bg);
            spr.drawString(Shot::grindHint(r), 6, y, 2);
        } else if(live) {
            spr.drawString("Not counted as a shot.", 6, y, 2); y += 16;
            spr.drawString("Wrong? Tap Make shot.", 6, y, 2);
        }
        drawRecording(6, 124, 204, 66, lvl, n, r, p);
        // buttons
        if(!fl) {
            snprintf(b, sizeof(b), "%s", r.yieldDg ? "Weight" : "Weight?");
            button(R_D_WEIGHT, b, p.button, p.fg);
            for(int i = 0; i < 3; i++) {
                bool on = r.taste == i + 1;
                uint16_t bg = on ? (i == 1 ? p.green : p.orange) : p.button;
                button(R_D_TASTE[i], TASTE_LABEL[i], bg, on ? p.ink : p.fg);
            }
        }
        button(R_D_KIND, fl ? "Make shot" : "Make flush", p.button, p.fg);
        int idx = live ? 0 : detailIdx;
        bool sure = confirmDelete == idx && (int32_t)(millis() - confirmUntil) < 0;
        button(R_D_DEL, sure ? "Sure?" : "Delete", sure ? p.red : p.button, sure ? p.ink : p.fg);
        button(R_D_CLOSE, live ? "Done" : "Back", p.accent, p.ink);
    }

    void drawResult(const Palette& p) {
        const ShotRecord* r = Shot::last();
        if(!r) return;
        drawDetail(p, *r, Shot::recLevel(), Shot::recLen(), true);
    }

    void openDetail(int idx) {
        ShotRecord r;
        if(!Shot::history(idx, r)) return;
        detailIdx = idx;
        dN = 0;
        if(r.traceId) Storage::readRun(r.traceId, dLvl, dRat, dN, SHOT_MAX_S * 10);
        confirmDelete = -1;
        mode = M_DETAIL;
    }

    void openWeight(int idx) {
        ShotRecord r;
        if(!Shot::history(idx, r)) return;
        yieldScratch = r.yieldDg ? r.yieldDg : Store::preset().yieldDg;
        editRecord = idx;
        editExtra = &yieldItem;
        mode = M_EDIT;
    }

    // ---------- signal meter ----------
    float meterHist[100];
    int meterN = 0;
    uint32_t meterSeq = 0;
    float meterPeak = 0, meterQuiet = 1e9;
    uint32_t meterPeakAt = 0;
    Rect R_METER_BACK = {8, 196, 100, 40};
    Rect R_METER_RESET = {212, 196, 100, 40};

    void meterStep() {
        VibWindow w;
        while(Imu::latest(w, meterSeq)) {
            memmove(meterHist, meterHist + 1, sizeof(float) * 99);
            meterHist[99] = w.level;
            if(meterN < 100) meterN++;
            if(w.level > meterPeak || millis() - meterPeakAt > 5000) { meterPeak = w.level; meterPeakAt = millis(); }
            if(w.level < meterQuiet) meterQuiet = w.level;
        }
    }

    void drawMeter(const Palette& p) {
        drawHeader("Signal meter", p);
        VibWindow w = Imu::peek();
        float th = Store::s.vibThresh, stopTh = th * Store::s.stopPct / 100.0f;
        float top = max(th * 4, meterPeak * 1.1f);
        char b[48];
        // big bar
        const int bx = 8, by = 40, bw = W - 16, bh = 34;
        spr.drawRect(bx, by, bw, bh, p.dim);
        bool pump = w.level > th && (!Store::s.pumpFilter || w.pumpRatio >= Store::s.pumpRatioMin);
        int fw = (int)((bw - 2) * constrain(w.level / top, 0.0f, 1.0f));
        spr.fillRect(bx + 1, by + 1, fw, bh - 2, pump ? p.green : p.accent);
        int tx = bx + 1 + (int)((bw - 2) * th / top);
        int sx = bx + 1 + (int)((bw - 2) * stopTh / top);
        spr.drawFastVLine(tx, by - 4, bh + 8, p.orange);
        spr.drawFastVLine(sx, by + bh / 2, bh / 2 + 4, p.dim);
        int pkx = bx + 1 + (int)((bw - 2) * constrain(meterPeak / top, 0.0f, 1.0f));
        spr.drawFastVLine(pkx, by + 1, bh - 2, p.fg);
        spr.setTextDatum(TL_DATUM);
        spr.setTextColor(p.fg, p.bg);
        snprintf(b, sizeof(b), "%.2f", w.level);
        spr.drawString(b, 8, 80, 4);
        spr.setTextColor(p.dim, p.bg);
        snprintf(b, sizeof(b), "start %.2f  stop %.2f  peak(5s) %.2f", th, stopTh, meterPeak);
        spr.drawString(b, 90, 80, 1);
        snprintf(b, sizeof(b), "pump 50 Hz share %.0f%%   quietest %.2f", w.pumpRatio * 100, meterQuiet < 1e8 ? meterQuiet : 0);
        spr.drawString(b, 90, 92, 1);
        float snr = meterQuiet > 0.001f && meterQuiet < 1e8 ? meterPeak / meterQuiet : 0;
        spr.setTextColor(snr > 6 ? p.green : snr > 3 ? p.orange : p.dim, p.bg);
        snprintf(b, sizeof(b), "pump/quiet x%.1f %s", snr, snr > 6 ? "good spot" : snr > 3 ? "OK" : "");
        spr.drawString(b, 8, 108, 2);
        // last 10 s
        const int gx = 8, gy = 128, gw = W - 16, gh = 62;
        spr.drawRect(gx, gy, gw, gh, p.track);
        int ty = gy + gh - 1 - (int)((gh - 2) * constrain(th / top, 0.0f, 1.0f));
        for(int xx = gx + 1; xx < gx + gw - 1; xx += 3) spr.drawPixel(xx, ty, p.orange);
        for(int i = 0; i < meterN; i++) {
            float v = meterHist[100 - meterN + i];
            int hgt = (int)((gh - 2) * constrain(v / top, 0.0f, 1.0f));
            int x = gx + 1 + (100 - meterN + i) * (gw - 2) / 100;
            spr.fillRect(x, gy + gh - 1 - hgt, max(1, (gw - 2) / 100), hgt, v > th ? p.green : p.accent);
        }
        button(R_METER_BACK, "Back", p.button, p.fg);
        button(R_METER_RESET, "Reset peak", p.button, p.fg);
        spr.setTextDatum(BC_DATUM);
        spr.setTextColor(p.dim, p.bg);
        spr.drawString("Try spots: biggest x-number wins", W / 2, 234, 1);
    }

    // ---------- cooling flush ----------
    uint32_t coolStart = 0;         // pump start (0 = waiting for the pump)
    uint32_t coolDone = 0;
    Rect R_COOL_BACK = {8, 196, 140, 40};

    void coolStep() {
        bool pump = Shot::pumpActive();
        if(!coolStart && pump) coolStart = millis();
        if(coolStart && !coolDone && millis() - coolStart >= Store::s.coolFlushS * 1000UL) {
            coolDone = millis();
            Extras::beep(Extras::B_TARGET);
        }
        if(coolDone && !pump && millis() - coolDone > 1500) {
            mode = M_PAGE;
            if(Shot::lastWasFlush()) Shot::dismissResult();
            showToast("Group cooled", 1500);
        }
        if(coolStart && !pump && !coolDone && millis() - Shot::lastPumpMs() > 1500) {
            coolStart = 0;                   // stopped early: start again
        }
    }

    void drawCool(const Palette& p) {
        drawHeader("Cooling flush", p);
        char b[32];
        spr.setTextDatum(MC_DATUM);
        if(!coolStart) {
            spr.setTextColor(p.fg, p.bg);
            spr.drawString("Start the pump now", W / 2, 80, 4);
            spr.setTextColor(p.dim, p.bg);
            snprintf(b, sizeof(b), "flush %d s, then stop", Store::s.coolFlushS);
            spr.drawString(b, W / 2, 112, 2);
        } else if(!coolDone) {
            float left = Store::s.coolFlushS - (millis() - coolStart) / 1000.0f;
            snprintf(b, sizeof(b), "%d", (int)ceilf(max(0.0f, left)));
            spr.setTextColor(p.orange, p.bg);
            spr.setTextSize(2);
            spr.drawString(b, W / 2, 110, 7);
            spr.setTextSize(1);
        } else {
            spr.setTextColor(p.green, p.bg);
            spr.drawString("STOP now", W / 2, 100, 4);
        }
        button(R_COOL_BACK, "Cancel", p.button, p.fg);
    }

    // ---------- backflush guide ----------
    // phase 0: detergent, ready?  1: detergent cycles  2: rinse, ready?  3: rinse cycles  4: done
    int bfPhase = 0, bfCycle = 0;
    bool bfOn = false;
    uint32_t bfStepAt = 0;
    Rect R_BF_LEFT = {8, 196, 140, 40};
    Rect R_BF_RIGHT = {172, 196, 140, 40};

    void bfStep() {
        if(bfPhase != 1 && bfPhase != 3) return;
        uint32_t len = (bfOn ? Store::s.bfOnS : Store::s.bfOffS) * 1000UL;
        if(millis() - bfStepAt < len) return;
        bfStepAt = millis();
        if(bfOn) {
            bfOn = false;
            Extras::beep(Extras::B_END);             // "pump off"
            bfCycle++;
            if(bfCycle >= Store::s.bfCycles) {
                bfPhase++;
                if(bfPhase == 4) {
                    Shot::serviceDone(Shot::BACKFLUSH);
                    Extras::beep(Extras::B_SAVED);
                }
            }
        } else {
            bfOn = true;
            Extras::beep(Extras::B_START);           // "pump on"
        }
    }

    void drawBf(const Palette& p) {
        drawHeader("Backflush guide", p);
        char b[48];
        spr.setTextDatum(TL_DATUM);
        int y = 40;
        auto line = [&](const char* s, uint16_t c, int font) {
            spr.setTextColor(c, p.bg);
            spr.drawString(s, 8, y, font);
            y += font == 4 ? 28 : 18;
        };
        switch(bfPhase) {
            case 0:
                line("1. Blind basket in,", p.fg, 4);
                line("   with backflush detergent.", p.fg, 2);
                line("   Lock in the portafilter, tap Start.", p.dim, 2);
                line("   Lift the lever when it says ON,", p.dim, 2);
                line("   lower it when it says OFF.", p.dim, 2);
                break;
            case 2:
                line("2. Rinse", p.fg, 4);
                line("   Rinse the basket, put it back", p.fg, 2);
                line("   without detergent, tap Start.", p.fg, 2);
                break;
            case 4:
                line("Backflush done", p.green, 4);
                line("Pull a flush and you're set.", p.fg, 2);
                line("Marked done on the Service page.", p.dim, 2);
                break;
            default: {
                float left = (bfOn ? Store::s.bfOnS : Store::s.bfOffS) - (millis() - bfStepAt) / 1000.0f;
                snprintf(b, sizeof(b), "%s %d / %d", bfPhase == 1 ? "Detergent" : "Rinse", bfCycle + 1, Store::s.bfCycles);
                line(b, p.dim, 4);
                spr.setTextDatum(MC_DATUM);
                spr.setTextColor(bfOn ? p.green : p.orange, p.bg);
                spr.drawString(bfOn ? "PUMP ON" : "OFF", W / 2, 100, 4);
                snprintf(b, sizeof(b), "%d", (int)ceilf(max(0.0f, left)));
                spr.setTextColor(p.fg, p.bg);
                spr.drawString(b, W / 2, 150, 7);
                break;
            }
        }
        button(R_BF_LEFT, bfPhase == 4 ? "Close" : "Cancel", p.button, p.fg);
        if(bfPhase == 0 || bfPhase == 2) button(R_BF_RIGHT, "Start", p.green, p.ink);
    }

    // ---------- pages ----------
    Rect R_CLOCK = {0, 0, 172, 62};
    Rect R_RECIPE = {176, 6, 140, 92};
    Rect R_START = {176, 104, 68, 44};
    Rect R_COOL = {248, 104, 68, 44};

    void drawHome(const Palette& p) {
        char b[48];
        // clock (tap = next theme)
        spr.setTextDatum(TL_DATUM);
        if(!Store::s.homeClock) {
            // no clock: machine name in its place
            spr.setTextColor(p.fg, p.bg);
            spr.drawString(Store::machineName(), 10, 14, 4);
        } else if(Net::timeValid()) {
            time_t now = time(nullptr);
            struct tm t;
            localtime_r(&now, &t);
            strftime(b, sizeof(b), "%H:%M", &t);
            spr.setTextColor(p.fg, p.bg);
        } else {
            strcpy(b, "--:--");
            spr.setTextColor(p.dim, p.bg);
        }
        if(Store::s.homeClock) spr.drawString(b, 10, 8, 7);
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
        if(!Store::s.homeLast) {
        } else if(lastRealShot(last)) {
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
        // bean bag
        const Bag* bg = Store::bag();
        if(bg && Store::s.homeBeans) {
            int d = Store::daysOffRoast();
            if(d >= 0) snprintf(b, sizeof(b), "%.16s  %dd off roast", bg->name, d);
            else snprintf(b, sizeof(b), "%.24s", bg->name);
            spr.setTextColor(d > 30 ? p.orange : p.dim, p.bg);
            spr.drawString(b, 10, 152, 2);
        }
        // buttons: manual start, cooling flush
        if(Store::s.homeButtons) {
            button(R_START, "Start", p.button, p.fg);
            button(R_COOL, "Cool", p.button, p.fg);
        }
        // warnings (one line)
        spr.setTextDatum(TL_DATUM);
        b[0] = 0;
        if(Shot::driftWarning()) strcpy(b, "! Pump feels different: check sensor");
        else for(int i = 0; i < Shot::NUM_SERVICE; i++) {
            if(Shot::serviceDue(i)) { snprintf(b, sizeof(b), "! %s due", Shot::serviceName(i)); break; }
        }
        if(b[0]) {
            spr.setTextColor(p.orange, p.bg);
            spr.drawString(b, 10, 168, 2);
        }
        // status line
        spr.setTextDatum(BL_DATUM);
        if(!Store::s.homeStatus && Imu::present()) {
        } else if(!Imu::present()) {
            spr.setTextColor(p.red, p.bg);
            strcpy(b, "No vibration sensor (check GY-521 on CN1)");
            spr.drawString(b, 10, CONTENT_H - 2, 2);
        } else if(Net::apMode()) {
            spr.setTextColor(p.accent, p.bg);
            spr.drawString("Wi-Fi setup: " + Store::apSsid(), 10, CONTENT_H - 2, 2);
        } else if(Net::connected()) {
            spr.setTextColor(p.dim, p.bg);
            spr.drawString(String(Store::machineName()) + "   " + Net::ip(), 10, CONTENT_H - 2, 2);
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
    Rect R_LOG_OPEN = {116, 164, 62, 36};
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
        snprintf(b, sizeof(b), "%.13s", rec.bean[0] ? rec.bean : "(no bean)");
        spr.drawString(b, 8, y + 2, 2);
        spr.setTextColor(p.dim, p.bg);
        static const char* TS[] = {"", " sour", " good", " bitter"};
        if(rec.yieldDg) snprintf(b, sizeof(b), "%.0fg%s", rec.yieldDg / 10.0f, TS[rec.taste & 3]);
        else snprintf(b, sizeof(b), "steady %d%%%s", rec.steadiness, TS[rec.taste & 3]);
        spr.drawString(b, 8, y + 20, 2);
        button(R_LOG_OPEN, "Open", p.button, p.fg);
        button(R_LOG_KIND, rec.flush ? "Shot" : "Flush", p.button, p.fg);
        bool sure = confirmDelete == histSel && (int32_t)(millis() - confirmUntil) < 0;
        button(R_LOG_DEL, sure ? "Sure?" : "Delete", sure ? p.red : p.button, sure ? p.ink : p.fg);
    }

    Rect serviceButton(int i) { return Rect{226, 38 + i * 52, 86, 42}; }
    Rect R_BF_GUIDE = {150, 38, 70, 42};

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
        button(R_BF_GUIDE, "Guide", p.button, p.fg);
        spr.setTextDatum(BL_DATUM);
        spr.setTextColor(p.dim, p.bg);
        snprintf(b, sizeof(b), "Lifetime: %lu shots, %lu flushes", (unsigned long)Store::c.lifetimeShots,
                 (unsigned long)Store::c.lifetimeFlushes);
        spr.drawString(b, 8, CONTENT_H - 2, 2);
    }

    Rect R_HOTSPOT = {8, 150, 200, 46};

    // ---------- QR codes (join the hotspot / open the web page) ----------
    uint8_t qrMod[57 * 57];          // up to QR version 10
    int qrN = 0;
    String qrText;

    void qrCopy(esp_qrcode_handle_t q) {
        qrN = min(57, esp_qrcode_get_size(q));
        for(int y = 0; y < qrN; y++)
            for(int x = 0; x < qrN; x++) qrMod[y * qrN + x] = esp_qrcode_get_module(q, x, y) ? 1 : 0;
    }

    // draws a QR code of text, as large as fits in size x size (white quiet zone included)
    void drawQr(const String& text, int x, int y, int size) {
        if(text != qrText) {
            qrText = text;
            qrN = 0;
            esp_qrcode_config_t cfg = {qrCopy, 10, ESP_QRCODE_ECC_LOW};
            esp_qrcode_generate(&cfg, text.c_str());
        }
        if(!qrN) return;
        int m = size / (qrN + 4);
        if(m < 1) m = 1;
        int full = m * (qrN + 4);
        spr.fillRect(x, y, full, full, TFT_WHITE);
        for(int yy = 0; yy < qrN; yy++)
            for(int xx = 0; xx < qrN; xx++)
                if(qrMod[yy * qrN + xx]) spr.fillRect(x + (xx + 2) * m, y + (yy + 2) * m, m, m, TFT_BLACK);
    }

    // Wi-Fi join code for phones: WIFI:T:WPA;S:<ssid>;P:<pass>;;
    String wifiQrText() {
        auto esc = [](const String& v) {
            String o;
            for(char ch : v) { if(strchr("\\;,:\"", ch)) o += '\\'; o += ch; }
            return o;
        };
        return "WIFI:T:WPA;S:" + esc(Store::apSsid()) + ";P:" + esc(String(Store::s.apPass)) + ";;";
    }

    String webQrText() {
        if(Net::apMode()) return "http://192.168.4.1/";
        return "http://" + Net::ip() + "/";
    }

    bool qrShow = false;
    int qrWhich = 0;                 // 0 join hotspot, 1 web page
    Rect R_QR = {216, 150, 100, 46};

    void drawWifiQr(const Palette& p) {
        bool canWeb = Net::apMode() || Net::connected();
        if(!Net::apMode()) qrWhich = 1;
        if(!canWeb) { qrShow = false; return; }
        drawQr(qrWhich == 0 ? wifiQrText() : webQrText(), 8, 34, 168);
        spr.setTextDatum(TL_DATUM);
        spr.setTextColor(p.fg, p.bg);
        int y = 40;
        if(qrWhich == 0) {
            spr.drawString("1. Scan to join", 186, y, 2); y += 18;
            spr.setTextColor(p.dim, p.bg);
            spr.drawString(Store::apSsid(), 186, y, 2); y += 18;
            spr.drawString(String("pw ") + Store::s.apPass, 186, y, 2); y += 26;
            spr.setTextColor(p.fg, p.bg);
            spr.drawString("Tap the code for", 186, y, 2); y += 18;
            spr.drawString("step 2: web page", 186, y, 2);
        } else {
            spr.drawString("Scan to open", 186, y, 2); y += 18;
            spr.drawString("the web page", 186, y, 2); y += 22;
            spr.setTextColor(p.dim, p.bg);
            spr.drawString(webQrText().substring(7), 186, y, 1); y += 14;
            if(Net::apMode()) spr.drawString("(after joining the hotspot)", 186, y, 1);
        }
        button(R_QR, "Back", p.button, p.fg);
    }

    void drawWifi(const Palette& p) {
        drawHeader("Wi-Fi", p);
        if(qrShow) { drawWifiQr(p); if(qrShow) return; }
        int y = 38;
        spr.setTextDatum(TL_DATUM);
        auto line = [&](const String& s, uint16_t c, int font) {
            spr.setTextColor(c, p.bg);
            spr.drawString(s, 8, y, font);
            y += font == 4 ? 28 : 18;
        };
        if(Net::apMode()) {
            line("Setup hotspot is on", p.accent, 4);
            line("On your phone, join Wi-Fi  " + Store::apSsid(), p.fg, 2);
            line(String("password  ") + Store::s.apPass, p.fg, 2);
            line("then open  http://192.168.4.1", p.fg, 2);
            line("and pick your home Wi-Fi.", p.dim, 2);
            button(R_QR, "QR code", p.accent, p.ink);
        } else if(Net::connected()) {
            line("Connected", p.green, 4);
            line(Net::ssid(), p.fg, 2);
            line("Open in a browser:", p.dim, 2);
            line("http://" + Net::ip() + "   or   http://" + Store::hostName() + ".local", p.fg, 2);
            button(R_HOTSPOT, "Start setup hotspot", p.button, p.fg);
            button(R_QR, "QR code", p.accent, p.ink);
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
        menuTop = constrain(menuTop, 0, max(0, nVisible() - SET_ROWS));
        for(int r = 0; r < SET_ROWS && menuTop + r < nVisible(); r++) {
            int i = menuTop + r;
            const Item& it = items[i];
            int y = SET_Y + r * SET_ROW;
            spr.fillRoundRect(0, y, 264, SET_ROW - 3, 5, p.track);
            spr.setTextDatum(ML_DATUM);
            spr.setTextColor(it.type == T_ACTION ? p.accent : p.fg, p.track);
            int nf = Store::s.bigText ? 4 : 2;
            String val = itemText(it);
            int vf = nf;
            if(spr.textWidth(it.name, nf) + spr.textWidth(val, vf) > 240) vf = 2;
            spr.drawString(it.name, 8, y + SET_ROW / 2 - 1, nf);
            spr.setTextDatum(MR_DATUM);
            spr.setTextColor(Store::s.bigText ? p.fg : p.dim, p.track);
            spr.drawString(val, 256, y + SET_ROW / 2 - 1, vf);
        }
        arrowUp(R_SET_UP, p.button, menuTop > 0 ? p.fg : p.dim);
        arrowDown(R_SET_DN, p.button, menuTop + SET_ROWS < nVisible() ? p.fg : p.dim);
    }

    // edit overlay
    Rect R_EDIT_MINUS = {8, 92, 96, 76};
    Rect R_EDIT_PLUS = {216, 92, 96, 76};
    Rect R_EDIT_OK = {112, 120, 96, 48};

    void drawEdit(const Palette& p) {
        const Item& it = curItem();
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
        } else if(it.ptr == &yieldScratch) {
            ShotRecord r;
            if(yieldScratch && Shot::history(editRecord, r) && r.doseDg)
                snprintf(b, sizeof(b), "ratio 1:%.2f  (dose %.1f g)", (float)yieldScratch / r.doseDg, r.doseDg / 10.0f);
        } else if(it.ptr == &Store::s.stopPct) {
            snprintf(b, sizeof(b), "stops below %.2f", Store::s.vibThresh * Store::s.stopPct / 100.0f);
        } else if(it.ptr == &uiProfile) {
            strcpy(b, "each machine keeps its own calibration");
        } else if(it.ptr == &Store::s.panel || it.ptr == &Store::s.invert) {
            strcpy(b, "pick what makes the colours look right");
        }
        spr.setTextDatum(BC_DATUM);
        spr.setTextColor(p.dim, p.bg);
        spr.drawString(b, W / 2, CONTENT_H - 4, 2);
    }

    Rect R_CAL_LEFT = {8, 192, 140, 42};
    Rect R_CAL_RIGHT = {172, 192, 140, 42};

    void drawCalib(const Palette& p) {
        spr.setTextDatum(TL_DATUM);
        spr.setTextColor(p.accent, p.bg);
        char b[56];
        snprintf(b, sizeof(b), "Calibrate: %s", Store::machineName());
        spr.drawString(b, 8, 4, 4);
        spr.drawFastHLine(0, 30, W, p.track);
        int y = 40;
        auto line = [&](const char* s, uint16_t c, int font) {
            spr.setTextColor(c, p.bg);
            spr.drawString(s, 8, y, font);
            y += font == 4 ? 28 : 18;
        };
        uint32_t t = millis() - cal.phaseStart;
        switch(cal.phase) {
            case CP_QUIET:
                line("1. Keep the machine quiet,", p.fg, 2);
                line("   hands off (pump off, grinder off).", p.fg, 2);
                snprintf(b, sizeof(b), "   %lu s", (unsigned long)(6 - min(6UL, (unsigned long)(t / 1000))));
                line(b, p.orange, 4);
                break;
            case CP_GRIND_WAIT:
                line("2. Run the grinder now", p.fg, 4);
                line("   if it sits near the machine.", p.fg, 2);
                line("   No grinder close by? Tap Skip.", p.dim, 2);
                break;
            case CP_GRIND:
                line("Measuring the grinder...", p.green, 4);
                break;
            case CP_PUMP_WAIT:
                snprintf(b, sizeof(b), "%d. Pump run %d of 3", 3, cal.run + 1);
                line(b, p.fg, 4);
                line("   Flush the group for about 5 s.", p.fg, 2);
                snprintf(b, sizeof(b), "   quiet max %.2f%s", cal.noiseMax, cal.grindN ? "" : "  (no grinder)");
                if(cal.grindN) snprintf(b, sizeof(b), "   quiet %.2f  grinder %.2f", cal.noiseMax, cal.grindMax);
                line(b, p.dim, 2);
                break;
            case CP_PUMP:
                snprintf(b, sizeof(b), "Measuring run %d...", cal.run + 1);
                line(b, p.green, 4);
                line("keep it running", p.fg, 2);
                break;
            case CP_PUMP_STOP:
                line(cal.run ? "Stop the pump." : "Stop.", p.fg, 4);
                line("Wait for the next step.", p.dim, 2);
                break;
            case CP_DONE:
                snprintf(b, sizeof(b), "New threshold %.2f", cal.newThresh);
                line(b, p.green, 4);
                snprintf(b, sizeof(b), "pump runs %.2f / %.2f / %.2f", cal.runLvl[0], cal.runLvl[1], cal.runLvl[2]);
                line(b, p.dim, 2);
                snprintf(b, sizeof(b), "runs agree within %.0f%%  %s", cal.spread * 100,
                         cal.spread < 0.25f ? "(good)" : "(mount firmer)");
                line(b, cal.spread < 0.25f ? p.dim : p.orange, 2);
                if(cal.newFilter) {
                    snprintf(b, sizeof(b), "pump filter on, min %.0f%%", cal.newRatio * 100);
                    line(b, p.dim, 2);
                }
                if(cal.why) line(cal.why, p.orange, 2);
                break;
            case CP_FAIL:
                line(cal.why ? cal.why : "No pump seen.", p.red, 2);
                y += 4;
                line("Check the sensor is firmly", p.fg, 2);
                line("on the machine body, then Retry.", p.fg, 2);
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
        button(R_CAL_LEFT, "Cancel", p.button, p.fg, 4);
        if(cal.phase == CP_GRIND_WAIT) button(R_CAL_RIGHT, "Skip", p.accent, p.ink, 4);
        if(cal.phase == CP_DONE) button(R_CAL_RIGHT, "Save", p.green, p.ink, 4);
        if(cal.phase == CP_FAIL) button(R_CAL_RIGHT, "Retry", p.accent, p.ink, 4);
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

    // ---------- screen check: a new panel / colour / rotation setting must be
    // confirmed with a tap, or it goes back by itself after 15 s ----------
    struct ScreenCfg { uint8_t panel, invert, swapRB, rotation; };
    ScreenCfg goodScreen;            // last setting that was confirmed (or booted fine)
    uint32_t checkUntil = 0;
    Rect R_CHK_KEEP = {24, 140, 132, 56}, R_CHK_UNDO = {164, 140, 132, 56};
    char rescueMsg[64] = "";
    uint32_t rescueUntil = 0;

    ScreenCfg curScreen() { return {Store::s.panel, Store::s.invert, Store::s.swapRB, Store::s.rotation}; }
    bool sameScreen(const ScreenCfg& a, const ScreenCfg& b) {
        return a.panel == b.panel && a.invert == b.invert && a.swapRB == b.swapRB && a.rotation == b.rotation;
    }
    bool checking() { return checkUntil && (int32_t)(millis() - checkUntil) < 0; }

    // call after any screen setting changed (Setup, web page, console)
    // Touches only count once the finger that made the change has lifted, 1 s
    // has passed, and a new touch went down after that. Keep needs two taps,
    // so a stray touch on an unreadable screen can't accept it.
    uint32_t checkArmAt = 0;
    bool checkNeedLift = false, checkFreshDown = false, checkKeepOnce = false;

    void screenChanged() {
        if(sameScreen(curScreen(), goodScreen)) { checkUntil = 0; return; }
        checkUntil = millis() + 15000;
        checkArmAt = millis() + 1000;
        checkNeedLift = true;
        checkFreshDown = false;
        checkKeepOnce = false;
        repeatDir = 0;
        isAsleep = false;
        lastWake = millis();
    }

    // The last confirmed screen setting lives in its own flash area, apart
    // from the settings, so it survives a restart in the middle of a check.
    void saveGoodScreen() {
        Preferences rp;
        rp.begin("e61boot", false);
        uint8_t g[4] = {goodScreen.panel, goodScreen.invert, goodScreen.swapRB, goodScreen.rotation};
        rp.putBytes("good", g, 4);
        rp.end();
    }

    void loadGoodScreen() {
        Preferences rp;
        rp.begin("e61boot", false);
        uint8_t g[4];
        bool have = rp.getBytesLength("good") == 4 && rp.getBytes("good", g, 4) == 4;
        rp.end();
        if(have && g[0] < NUM_PANELS && g[1] <= 1 && g[2] <= 1 && g[3] <= 1) {
            goodScreen = {g[0], g[1], g[2], g[3]};
        } else {
            goodScreen = curScreen();         // first start: what it booted with counts as good
            saveGoodScreen();
        }
    }

    void screenKeep() {
        goodScreen = curScreen();
        saveGoodScreen();
        checkUntil = 0;
        Store::save();
        Extras::beep(Extras::B_SAVED);
        showToast("Screen kept", 1200);
    }

    void screenUndo() {
        Store::s.panel = goodScreen.panel; Store::s.invert = goodScreen.invert;
        Store::s.swapRB = goodScreen.swapRB; Store::s.rotation = goodScreen.rotation;
        checkUntil = 0;
        setupPanel();
        Store::save();
        showToast("Screen put back", 1500);
    }

    void drawScreenCheck(const Palette& p) {
        if(!checking()) return;
        // plain black / white so it reads on any wrong colour setting
        spr.fillRect(8, 20, W - 16, 196, TFT_WHITE);
        spr.drawRect(10, 22, W - 20, 192, TFT_BLACK);
        spr.setTextDatum(MC_DATUM);
        spr.setTextColor(TFT_BLACK, TFT_WHITE);
        spr.drawString("Can you read this?", W / 2, 52, 4);
        char b[48];
        snprintf(b, sizeof(b), "Tap Keep twice, or it goes back in %d s", (int)((int32_t)(checkUntil - millis()) / 1000) + 1);
        spr.drawString(b, W / 2, 86, 2);
        if(rescueUntil && (int32_t)(millis() - rescueUntil) < 0) spr.drawString(rescueMsg, W / 2, 106, 2);
        else spr.drawString("Red / green / blue look wrong? Undo.", W / 2, 106, 2);
        spr.fillRoundRect(R_CHK_KEEP.x, R_CHK_KEEP.y, R_CHK_KEEP.w, R_CHK_KEEP.h, 8, TFT_BLACK);
        spr.setTextColor(TFT_WHITE, TFT_BLACK);
        spr.drawString(checkKeepOnce ? "Again" : "Keep", R_CHK_KEEP.x + R_CHK_KEEP.w / 2, R_CHK_KEEP.y + R_CHK_KEEP.h / 2, 4);
        spr.drawRoundRect(R_CHK_UNDO.x, R_CHK_UNDO.y, R_CHK_UNDO.w, R_CHK_UNDO.h, 8, TFT_BLACK);
        spr.setTextColor(TFT_BLACK, TFT_WHITE);
        spr.drawString("Undo", R_CHK_UNDO.x + R_CHK_UNDO.w / 2, R_CHK_UNDO.y + R_CHK_UNDO.h / 2, 4);
    }

    void drawRescue(const Palette& p) {
        if(!rescueUntil || (int32_t)(millis() - rescueUntil) >= 0 || checking()) return;
        spr.fillRect(0, 0, W, 40, TFT_WHITE);
        spr.setTextDatum(MC_DATUM);
        spr.setTextColor(TFT_BLACK, TFT_WHITE);
        spr.drawString(rescueMsg, W / 2, 12, 2);
        spr.drawString("Readable? Tap Keep twice. Still wrong? RST 3 times again.", W / 2, 29, 1);
    }

    // Screen rescue without a working screen: 3 resets (RST button or
    // unplugging), each within 8 s of the last start, switch to the next panel
    // type. Counted in its own flash area so it works even if the settings are odd.
    void bootRescueCheck() {
        Preferences rp;
        rp.begin("e61boot", false);
        uint8_t n = rp.getUChar("quick", 0) + 1;
        if(n >= 3) {
            n = 0;
            Store::s.panel = (Store::s.panel + 1) % NUM_PANELS;
            Store::s.invert = 0;
            Store::s.swapRB = 0;
            Store::save();
            snprintf(rescueMsg, sizeof(rescueMsg), "Screen rescue: trying %s", PANEL_NAMES[Store::s.panel]);
            rescueUntil = millis() + 20000;
            Serial.println(rescueMsg);
        }
        rp.putUChar("quick", n);
        rp.end();
    }

    void bootRescueClear() {
        static bool cleared = false;
        if(cleared || millis() < 8000) return;
        cleared = true;
        Preferences rp;
        rp.begin("e61boot", false);
        rp.putUChar("quick", 0);
        rp.end();
    }

    // ---------- idle screen (clock or logo) ----------
    bool shotScreen();
    void startTouchCal();
    void drawLogo(int ox, int oy, int size, uint16_t bg);
    bool idleActive() {
        if(!Store::s.idleMode || mode != M_PAGE || shotScreen() || Net::updating() || page == SETUP) return false;
        return millis() - lastWake > (uint32_t)Store::s.idleMin * 60000UL;
    }

    void drawIdle(const Palette& p) {
        char b[32];
        bool tv = Net::timeValid();
        struct tm t;
        if(tv) { time_t now = time(nullptr); localtime_r(&now, &t); }
        spr.setTextDatum(MC_DATUM);
        if(Store::s.idleMode == 2) {
            drawLogo((W - 170) / 2, 8, 170, p.bg);
            if(tv) {
                strftime(b, sizeof(b), "%H:%M", &t);
                spr.setTextColor(p.dim, p.bg);
                spr.drawString(b, W / 2, 206, 4);
            }
            return;
        }
        if(tv) strftime(b, sizeof(b), "%H:%M", &t); else strcpy(b, "--:--");
        spr.setTextColor(p.fg, p.bg);
        spr.setTextSize(2);
        spr.drawString(b, W / 2, 96, 7);
        spr.setTextSize(1);
        spr.setTextColor(p.dim, p.bg);
        if(tv) { strftime(b, sizeof(b), "%A %d %B", &t); spr.drawString(b, W / 2, 168, 4); }
        ShotRecord last;
        if(lastRealShot(last)) {
            long ago = lastShotAgo(last);
            snprintf(b, sizeof(b), "last shot %.1f s  %s", last.durationDs / 10.0f, ago >= 0 ? fmtAgo(ago).c_str() : "");
            spr.drawString(b, W / 2, 204, 2);
        }
        if(Store::s.warmupMin && Ui::warmupLeftS() == 0) {
            spr.setTextColor(p.green, p.bg);
            spr.drawString("READY", W / 2, 226, 2);
        }
    }

    // ---------- wipe-down lock ----------
    uint32_t lockUntil = 0;
    void startLock() {
        lockUntil = millis() + (uint32_t)Store::s.wipeLockS * 1000;
        mode = M_LOCK;
        Extras::beep(Extras::B_CLICK);
    }

    void drawLock(const Palette& p) {
        int left = max(0, (int)((int32_t)(lockUntil - millis()) / 1000) + 1);
        spr.setTextDatum(MC_DATUM);
        spr.setTextColor(p.accent, p.bg);
        spr.drawString("Screen locked", W / 2, 60, 4);
        spr.setTextColor(p.fg, p.bg);
        spr.setTextSize(2);
        spr.drawNumber(left, W / 2, 128, 7);
        spr.setTextSize(1);
        spr.setTextColor(p.dim, p.bg);
        spr.drawString("Wipe away: touch is off until the count ends", W / 2, 200, 2);
    }

    // ---------- undo a delete ----------
    uint32_t undoUntil = 0;
    Rect R_UNDO = {40, 84, 240, 56};
    void startUndo() { undoUntil = millis() + 5000; toastUntil = 0; }
    bool undoVisible() { return undoUntil && (int32_t)(millis() - undoUntil) < 0 && Shot::canUndo(); }

    void drawUndo(const Palette& p) {
        if(!undoVisible()) return;
        spr.fillRoundRect(R_UNDO.x, R_UNDO.y, R_UNDO.w, R_UNDO.h, 8, p.accent);
        spr.setTextDatum(MC_DATUM);
        spr.setTextColor(p.ink, p.accent);
        int left = (int)((int32_t)(undoUntil - millis()) / 1000) + 1;
        char b[32];
        snprintf(b, sizeof(b), "Deleted. Tap to undo (%d)", left);
        spr.drawString(b, W / 2, R_UNDO.y + R_UNDO.h / 2 + 1, 2);
    }

    // ---------- first-run walkthrough ----------
    int wizStep = 0;
    bool wizActive = false;
    uint32_t wizSeq = 0;
    float wizLevel = 0, wizPeak = 0;
    Rect W_B1 = {8, 150, 100, 46}, W_B2 = {112, 150, 96, 46}, W_B3 = {212, 150, 104, 46};
    Rect W_SKIP = {236, 2, 80, 28};
    const int WIZ_STEPS = 5;

    void startWizard() { wizStep = 0; wizActive = true; wizPeak = 0; mode = M_WIZ; }
    void endWizard() {
        wizActive = false;
        Store::s.firstRunDone = 1;
        Store::save();
        mode = M_PAGE;
        page = HOME;
    }

    void wizardStep() {
        VibWindow w;
        if(Imu::latest(w, wizSeq)) {
            wizLevel = w.level;
            wizPeak = max(wizPeak * 0.98f, w.level);
        }
    }

    void drawWizard(const Palette& p) {
        static const char* TITLES[] = {"Screen colours", "Touch", "Machine", "Vibration sensor", "Wi-Fi"};
        char b[48];
        snprintf(b, sizeof(b), "%d/%d %s", wizStep + 1, WIZ_STEPS, TITLES[wizStep]);
        spr.setTextDatum(TL_DATUM);
        spr.setTextColor(p.accent, p.bg);
        spr.drawString(b, 8, 6, 4);
        button(W_SKIP, "Skip all", p.track, p.dim);
        spr.setTextColor(p.fg, p.bg);
        int y = 44;
        auto line = [&](const char* t) { spr.setTextColor(p.fg, p.bg); spr.drawString(t, 8, y, 2); y += 18; };
        switch(wizStep) {
            case 0: {
                line("Do these say what colour they are?");
                const char* nm[3] = {"Red", "Green", "Blue"};
                uint16_t cc[3] = {rgb(255, 0, 0), rgb(0, 255, 0), rgb(0, 0, 255)};
                for(int i = 0; i < 3; i++) {
                    spr.fillRoundRect(8 + i * 104, 70, 96, 60, 6, cc[i]);
                    spr.setTextDatum(MC_DATUM);
                    spr.setTextColor(i == 1 ? TFT_BLACK : TFT_WHITE, cc[i]);
                    spr.drawString(nm[i], 56 + i * 104, 100, 4);
                }
                spr.setTextDatum(TL_DATUM);
                snprintf(b, sizeof(b), "Panel: %s", PANEL_NAMES[Store::s.panel]);
                button(W_B1, b, p.button, p.fg, 1);
                button(W_B2, "Swap R/B", p.button, p.fg);
                button(W_B3, "Yes, next", p.accent, p.ink);
                break;
            }
            case 1:
                line("Did your taps land where you pressed?");
                line("If buttons react in the wrong place,");
                line("calibrate: tap three crosses with a");
                line("fingernail.");
                button(W_B1, "Calibrate", p.button, p.fg);
                button(W_B3, "Works, next", p.accent, p.ink);
                break;
            case 2:
                line("Which machine is this timer on?");
                line("Each one keeps its own calibration.");
                button(W_B1, Store::s.prof[0].name, Store::s.profile == 0 ? p.accent : p.button, Store::s.profile == 0 ? p.ink : p.fg);
                button(W_B2, Store::s.prof[1].name, Store::s.profile == 1 ? p.accent : p.button, Store::s.profile == 1 ? p.ink : p.fg);
                button(W_B3, "Next", p.accent, p.ink);
                break;
            case 3: {
                if(!Imu::present()) {
                    spr.setTextColor(p.red, p.bg);
                    spr.drawString("No GY-521 found on CN1.", 8, y, 2); y += 18;
                    line("Check the 4 wires, then restart.");
                } else {
                    line("Flush the group for a few seconds:");
                    line("the bar should jump when the pump runs.");
                    float top = max(Store::s.vibThresh * 4, 0.2f);
                    spr.drawRect(8, 92, 304, 22, p.dim);
                    spr.fillRect(9, 93, (int)(302 * constrain(wizLevel / top, 0.0f, 1.0f)), 20, wizLevel >= Store::s.vibThresh ? p.green : p.accent);
                    int px = 9 + (int)(302 * constrain(wizPeak / top, 0.0f, 1.0f));
                    spr.drawFastVLine(min(px, 310), 92, 22, p.orange);
                    int tx = 9 + (int)(302 * constrain(Store::s.vibThresh / top, 0.0f, 1.0f));
                    spr.drawFastVLine(tx, 88, 30, p.fg);
                    snprintf(b, sizeof(b), "now %.2f   start level %.2f", wizLevel, Store::s.vibThresh);
                    spr.setTextColor(p.dim, p.bg);
                    spr.drawString(b, 8, 122, 2);
                }
                button(W_B1, "Calibrate", p.button, p.fg);
                button(W_B3, "Next", p.accent, p.ink);
                break;
            }
            case 4:
                if(Net::connected()) {
                    line("Connected to your Wi-Fi.");
                    snprintf(b, sizeof(b), "Web page: %s.local", Store::hostName().c_str());
                    line(b);
                } else if(Net::apMode()) {
                    drawQr(wifiQrText(), 8, 40, 108);
                    spr.setTextColor(p.fg, p.bg);
                    spr.drawString("Scan to join, then", 124, 44, 2);
                    spr.drawString("open 192.168.4.1", 124, 62, 2);
                    spr.drawString("to pick your Wi-Fi.", 124, 80, 2);
                    spr.setTextColor(p.dim, p.bg);
                    spr.drawString(Store::apSsid(), 124, 104, 2);
                    spr.drawString(String("pw ") + Store::s.apPass, 124, 122, 2);
                } else {
                    line("Optional: Wi-Fi gives you the web page,");
                    line("history, phone alerts and Home Assistant.");
                    button(W_B1, "Set up", p.button, p.fg);
                }
                button(W_B3, "Done", p.accent, p.ink);
                break;
        }
    }

    void handleWizardTouch(const Touch::Info& in) {
        if(in.ev != Touch::TAP) return;
        if(W_SKIP.hit(in.x, in.y)) { endWizard(); return; }
        bool b1 = W_B1.hit(in.x, in.y), b2 = W_B2.hit(in.x, in.y), b3 = W_B3.hit(in.x, in.y);
        switch(wizStep) {
            case 0:
                if(b1) { Store::s.panel = (Store::s.panel + 1) % NUM_PANELS; setupPanel(); screenChanged(); }
                else if(b2) { Store::s.swapRB ^= 1; setupPanel(); screenChanged(); }
                break;
            case 1: if(b1) { startTouchCal(); return; } break;
            case 2:
                if(b1 || b2) { Store::switchProfile(b1 ? 0 : 1); refreshPresetItems(); Store::save(); }
                break;
            case 3: if(b1 && Imu::present()) { calibStart(); return; } break;
            case 4: if(b1 && !Net::connected() && !Net::apMode()) Net::startSetupHotspot(); break;
        }
        if(b3) {
            if(wizStep + 1 >= WIZ_STEPS) endWizard();
            else { wizStep++; wizPeak = 0; }
            Extras::beep(Extras::B_CLICK);
        }
    }

    bool shotScreen() {
        Shot::State s = Shot::state();
        return mode == M_PAGE && (s == Shot::RUNNING || s == Shot::ARMING || s == Shot::RESULT);
    }

    // A look file has the whole screen during a shot. Messages and questions are drawn by the timer
    // itself, so the built-in face takes over while one is up.
    bool lookUp = false;             // a look is on the screen now
    bool overlayUp() {
        return (int32_t)(millis() - toastUntil) < 0 || undoVisible() || checking() ||
               (rescueUntil && (int32_t)(millis() - rescueUntil) < 0);
    }
    bool drawLook() {
        Shot::State s = Shot::state();
        bool shot = (s == Shot::RUNNING || s == Shot::ARMING) && (mode == M_PAGE || mode == M_LOCK);
        lookUp = shot && !Net::updating() && !overlayUp() && LookPlay::draw(tft, (uint8_t*)spr.getPointer(), !lookUp);
        return lookUp;
    }

    void render() {
        if(!sprOk || drawLook()) return;
        Palette p = pal();
        spr.fillSprite(p.bg);
        if(Net::updating()) drawUpdating(p);
        else if(mode == M_TOUCHCAL) drawTouchCal(p);
        else if(mode == M_WIZ) drawWizard(p);
        else if(mode == M_LOCK && Shot::state() != Shot::RUNNING && Shot::state() != Shot::ARMING) drawLock(p);
        else if(mode == M_LOCK) drawShot(p);
        else if(idleActive()) drawIdle(p);
        else if(mode == M_CALIB) drawCalib(p);
        else if(mode == M_METER) drawMeter(p);
        else if(mode == M_COOL) drawCool(p);
        else if(mode == M_BF) drawBf(p);
        else if(mode == M_DETAIL) {
            ShotRecord r;
            if(Shot::history(detailIdx, r)) drawDetail(p, r, dLvl, dN, false);
            else mode = M_PAGE;
        }
        else if(shotScreen() && Shot::state() == Shot::RESULT) drawResult(p);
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
        drawUndo(p);
        drawRescue(p);
        drawScreenCheck(p);
        spr.pushSprite(0, 0);
    }

    void drawLogo(int ox, int oy, int size, uint16_t bg) {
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
    }

    void splash() {
        if(!sprOk) return;
        spr.fillSprite(TFT_BLACK);
        drawLogo((W - 200) / 2, 6, 200, TFT_BLACK);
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
            screenChanged();
        }
        if(it.ptr == &Store::s.preset) refreshPresetItems();
        if(it.ptr == &Store::s.pumpHz) Imu::setPumpHz(Store::s.pumpHz);
        if(it.ptr == &uiProfile) { Store::switchProfile(uiProfile); refreshPresetItems(); }
        if(it.ptr == &uiLook) Store::s.look = lookNums[uiLook];
        if(it.ptr == &uiBag) Store::s.activeBag = uiBag ? uiBag - 1 : 255;
        if(it.ptr == &Store::s.setupAdvanced) menuTop = 0;
    }

    void stepItem(int dir) {
        const Item& it = curItem();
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
            case A_METER: meterN = 0; meterPeak = 0; meterQuiet = 1e9; mode = M_METER; break;
            case A_CLEARDRIFT: Shot::clearDrift(); Store::save(); showToast("Drift reset"); break;
            case A_LOCK: leaveSetup(); startLock(); break;
            case A_WIZARD: leaveSetup(); startWizard(); break;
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
        if(R_CAL_LEFT.hit(in.x, in.y)) {
            mode = M_PAGE;
            showToast("Cancelled");
            return;
        }
        if(R_CAL_RIGHT.hit(in.x, in.y)) {
            if(cal.phase == CP_GRIND_WAIT) calPhase(CP_PUMP_WAIT);
            else if(cal.phase == CP_DONE) {
                Store::s.vibThresh = cal.newThresh;
                Store::s.pumpRatioMin = cal.newRatio;
                Store::s.pumpFilter = cal.newFilter;
                Store::s.grinderLvl = cal.grindN ? cal.grindMax : 0;
                Shot::clearDrift();          // new mounting = new normal
                Store::save();
                showToast("Calibration saved");
                mode = M_PAGE;
            } else if(cal.phase == CP_FAIL) {
                calibStart();
            }
        }
    }

    void finishExtraEdit() {
        if(editExtra == &yieldItem && editRecord >= 0) {
            Shot::setYield(editRecord, yieldScratch);
            showToast("Weight saved", 1000);
        }
        bool fromLog = editRecord >= 0 && Shot::state() != Shot::RESULT;
        editExtra = nullptr;
        // back to where the weight was asked for
        if(fromLog && editRecord == detailIdx && page == HISTORY) mode = M_DETAIL;
        else mode = M_PAGE;
        editRecord = -1;
    }

    void handleDetailTouch(const Touch::Info& in, bool live);

    void handleOtherModes(const Touch::Info& in) {
        if(in.ev != Touch::TAP) return;
        switch(mode) {
            case M_DETAIL: handleDetailTouch(in, false); break;
            case M_METER:
                if(R_METER_BACK.hit(in.x, in.y)) mode = M_PAGE;
                else if(R_METER_RESET.hit(in.x, in.y)) { meterPeak = 0; meterQuiet = 1e9; }
                break;
            case M_COOL:
                if(R_COOL_BACK.hit(in.x, in.y)) mode = M_PAGE;
                break;
            case M_BF:
                if(R_BF_LEFT.hit(in.x, in.y)) mode = M_PAGE;
                else if(R_BF_RIGHT.hit(in.x, in.y) && (bfPhase == 0 || bfPhase == 2)) {
                    bfPhase++; bfCycle = 0; bfOn = true; bfStepAt = millis();
                    Extras::beep(Extras::B_START);
                }
                break;
            default: break;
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
            if(editExtra) {
                if(R_EDIT_OK.hit(in.x, in.y) || in.y >= TAB_Y) finishExtraEdit();
                return;
            }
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

    // taps on a shot's details (result screen: idx 0 live; log: detailIdx)
    void handleDetailTouch(const Touch::Info& in, bool live) {
        if(in.ev != Touch::TAP) return;
        int idx = live ? 0 : detailIdx;
        ShotRecord r;
        if(!Shot::history(idx, r)) { mode = M_PAGE; return; }
        if(R_D_CLOSE.hit(in.x, in.y)) {
            if(live) Shot::dismissResult();
            else mode = M_PAGE;
            return;
        }
        if(R_D_KIND.hit(in.x, in.y)) {
            Shot::setFlush(idx, !r.flush);
            showToast(r.flush ? "Saved as shot" : "Saved as flush", 1200);
            return;
        }
        if(R_D_DEL.hit(in.x, in.y)) {
            if(confirmDelete == idx && (int32_t)(millis() - confirmUntil) < 0) {
                Shot::remove(idx);
                confirmDelete = -1;
                startUndo();
                if(!live) mode = M_PAGE;
            } else {
                confirmDelete = idx;
                confirmUntil = millis() + 3000;
            }
            return;
        }
        if(r.flush) return;
        if(R_D_WEIGHT.hit(in.x, in.y)) { openWeight(idx); return; }
        for(int i = 0; i < 3; i++) {
            if(R_D_TASTE[i].hit(in.x, in.y)) {
                Shot::setTaste(idx, r.taste == i + 1 ? 0 : i + 1);
                Extras::beep(Extras::B_CLICK);
                return;
            }
        }
    }

    void handlePageTouch(const Touch::Info& in) {
        Shot::State s = Shot::state();
        if(s == Shot::RESULT) { handleDetailTouch(in, true); return; }
        if(s == Shot::RUNNING || s == Shot::ARMING) {
            if(lookUp || Store::s.shotFace == 2) {     // look file or minimal: hold = stop, tap = first drip
                if(in.ev == Touch::LONG) { Shot::manualStop(); Extras::beep(Extras::B_CLICK); }
                else if(in.ev == Touch::TAP && Shot::dripS() == 0) { Shot::markDrip(); Extras::beep(Extras::B_CLICK); }
                return;
            }
            if(in.ev != Touch::TAP) return;
            const Rect& stop = (Store::s.digitSize && Store::s.shotFace == 0) ? R_STOP_BIG : R_STOP;
            if(stop.hit(in.x, in.y)) {
                Shot::manualStop();
                Extras::beep(Extras::B_CLICK);
            } else if(Shot::dripS() == 0) {
                Shot::markDrip();                   // anywhere else: first drip
                Extras::beep(Extras::B_CLICK);
            }
            return;
        }

        if(in.ev == Touch::TAP && in.y >= TAB_Y) {
            gotoPage((Page)min(NUM_PAGES - 1, in.x / (W / NUM_PAGES)));
            return;
        }
        if(in.ev == Touch::SWIPE) {                 // swipe left = next tab, right = previous
            int dir = in.dy < 0 ? 1 : -1;
            gotoPage((Page)((page + NUM_PAGES + dir) % NUM_PAGES));
            return;
        }
        if(page == SETUP) setupActivity = millis();

        switch(page) {
            case HOME:
                if(in.ev == Touch::LONG) { startLock(); break; }
                if(in.ev != Touch::TAP) break;
                if(Store::s.homeButtons && R_START.hit(in.x, in.y)) {
                    Shot::manualStart();
                    Extras::beep(Extras::B_START);
                } else if(Store::s.homeButtons && R_COOL.hit(in.x, in.y)) {
                    coolStart = coolDone = 0;
                    mode = M_COOL;
                } else if(R_RECIPE.hit(in.x, in.y)) {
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
                    else if(n && R_LOG_OPEN.hit(in.x, in.y)) openDetail(histSel);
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
                            startUndo();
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
                if(R_BF_GUIDE.hit(in.x, in.y)) { bfPhase = 0; bfCycle = 0; bfOn = false; mode = M_BF; break; }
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
                if(in.ev == Touch::TAP && qrShow) {
                    if(R_QR.hit(in.x, in.y)) qrShow = false;
                    else if(in.x < 190 && Net::apMode()) qrWhich ^= 1;
                    break;
                }
                if(in.ev == Touch::TAP && R_QR.hit(in.x, in.y) && (Net::apMode() || Net::connected())) {
                    qrShow = true; qrWhich = Net::apMode() ? 0 : 1;
                    break;
                }
                if(in.ev == Touch::TAP && !Net::apMode() && R_HOTSPOT.hit(in.x, in.y)) {
                    Net::startSetupHotspot();
                }
                break;
            case SETUP:
                if(in.ev == Touch::DRAG) {
                    menuScroll -= in.dy / (float)SET_ROW;
                    int whole = (int)menuScroll;
                    if(whole) { menuTop = constrain(menuTop + whole, 0, nVisible() - SET_ROWS); menuScroll -= whole; }
                } else if(in.ev == Touch::TAP) {
                    if(R_SET_UP.hit(in.x, in.y)) menuTop = max(0, menuTop - SET_ROWS + 1);
                    else if(R_SET_DN.hit(in.x, in.y)) menuTop = min(nVisible() - SET_ROWS, menuTop + SET_ROWS - 1);
                    else if(in.x < 264 && in.y >= SET_Y && in.y < SET_Y + SET_ROWS * SET_ROW) {
                        int i = menuTop + (in.y - SET_Y) / SET_ROW;
                        if(i >= nVisible()) break;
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
    loadGoodScreen();
    bootRescueCheck();
    setupPanel();
    // A rescue, or a change from the web page / console that was never
    // confirmed before a restart, still needs its Keep: with nobody there it
    // goes back to the last confirmed setting.
    screenChanged();
    loadThemeFile();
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
    if(!Store::s.firstRunDone) startWizard();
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
    bootRescueClear();
    if(checkUntil && !checking()) screenUndo();          // not confirmed in time
    if(checking()) {
        repeatDir = 0;                                   // no auto-repeat under the box
        if(checkNeedLift && !Touch::down() && in.ev != Touch::DOWN) {
            checkNeedLift = false;
            checkArmAt = max(checkArmAt, millis() + 1000);
        }
        bool armed = !checkNeedLift && (int32_t)(millis() - checkArmAt) >= 0;
        if(in.ev == Touch::DOWN && armed) checkFreshDown = true;
        if(in.ev == Touch::TAP && armed && checkFreshDown) {
            if(R_CHK_KEEP.hit(in.x, in.y)) {
                if(checkKeepOnce) screenKeep(); else { checkKeepOnce = true; Extras::beep(Extras::B_CLICK); }
            } else if(R_CHK_UNDO.hit(in.x, in.y)) screenUndo();
            checkFreshDown = false;
        }
        if(in.ev != Touch::NONE) lastWake = millis();
        in.ev = Touch::NONE;
    }
    if(input && idleActive()) {                      // a touch on the idle screen only wakes it
        swallowTouch = true;
        in.ev = Touch::NONE;
    }
    if(in.ev == Touch::TAP && undoVisible() && R_UNDO.hit(in.x, in.y)) {
        if(Shot::undoRemove()) { showToast("Restored", 1200); Extras::beep(Extras::B_CLICK); }
        undoUntil = 0;
        in.ev = Touch::NONE;
    }
    if(input || Touch::down()) lastWake = millis();
    if(Shot::pumpActive()) lastWake = millis();

    switch(mode) {
        case M_TOUCHCAL: touchCalStep(); break;
        case M_CALIB: handleCalibTouch(in); calibStep(); break;
        case M_EDIT: handleEditTouch(in); editRepeat(); break;
        case M_METER: handleOtherModes(in); meterStep(); break;
        case M_COOL: handleOtherModes(in); coolStep(); break;
        case M_BF: handleOtherModes(in); bfStep(); break;
        case M_DETAIL: handleOtherModes(in); break;
        case M_WIZ: handleWizardTouch(in); wizardStep(); break;
        case M_LOCK: if((int32_t)(millis() - lockUntil) >= 0) { mode = M_PAGE; Extras::beep(Extras::B_CLICK); } break;
        default: handlePageTouch(in); break;
    }
    // back to the walkthrough after its touch or sensor calibration
    if(wizActive && mode == M_PAGE) mode = M_WIZ;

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
        preBeeped = false;
        flashUntil = 0;
        loadBest();
        // the timer takes over the screen (not during the guides)
        if(mode == M_EDIT || mode == M_DETAIL || mode == M_METER) { mode = M_PAGE; editExtra = nullptr; editRecord = -1; }
    }
    if(s == Shot::RUNNING && !preBeeped && Store::s.preBeepS && Store::preset().targetS > Store::s.preBeepS &&
       Shot::elapsedS() >= Store::preset().targetS - Store::s.preBeepS) {
        preBeeped = true;
        Extras::beep(Extras::B_PRE);
    }
    if(s == Shot::RUNNING && !targetBeeped && Store::preset().targetS &&
       Shot::elapsedS() >= Store::preset().targetS) {
        targetBeeped = true;
        Extras::beep(Extras::B_TARGET);
        if(Store::s.targetFlash) flashUntil = millis() + 2000;
    }
    if(s == Shot::RESULT && prevState == Shot::RUNNING && !Shot::lastWasFlush()) Extras::beep(Extras::B_END);
    prevState = s;

    // alert flash. A look also shows the target flash this way
    bool alerting = s == Shot::RUNNING && ((Store::s.alertS > 0 && Shot::elapsedS() >= Store::s.alertS) ||
                                           (lookUp && (int32_t)(millis() - flashUntil) < 0));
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
    uint32_t frameMs = (s == Shot::RUNNING || s == Shot::ARMING || mode == M_EDIT || mode == M_METER) ? 60 : 120;
    if(idleActive()) frameMs = 1000;
    if(Shot::takeSensorLost()) {
        showToast("Sensor lost - check CN1", 4000);
        Extras::beep(Extras::B_ERROR);
    }
    if(!isAsleep && (millis() - lastFrame >= frameMs || input)) {
        lastFrame = millis();
        render();
    }
}

bool calibrating() { return mode == M_CALIB || mode == M_BF || mode == M_WIZ; }
bool asleep() { return isAsleep; }
bool nightTime() { return isNight(); }

void wake() {
    lastWake = millis();
    isAsleep = false;
}

void applyDisplaySettings() {
    setupPanel();
    screenChanged();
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

void looksChanged() {
    if(mode == M_EDIT) mode = M_PAGE;        // the value being edited may be gone
    refreshPresetItems();
    if(!uiLook && Store::s.look && !Looks::find(Store::s.look) && Looks::onCard()) { Store::s.look = 0; Store::save(); }
    wake();
}

int themeCount() { return NUM_THEMES; }
const char* themeName(int i) { return i >= 0 && i < NUM_THEMES ? themeDef(i).name : ""; }

String setThemes(const String& txt) {
    String why;
    int n = parseThemes(txt, false, why);
    if(n < 0) return "Not saved: " + why;
    File f = LittleFS.open("/themes.json", "w");
    if(!f) return "Not saved: no room on the timer";
    f.print(txt);
    f.close();
    loadThemeFile();
    refreshPresetItems();
    return "Saved " + String(n) + " theme" + (n == 1 ? "" : "s") + ". Pick one in Setup > Theme.";
}

String themesFile() {
    File f = LittleFS.open("/themes.json", "r");
    if(!f) return "[]";
    String t = f.readString();
    f.close();
    return t;
}

}
