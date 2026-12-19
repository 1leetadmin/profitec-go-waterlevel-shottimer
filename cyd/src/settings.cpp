#include "settings.h"
#include "config.h"
#include <Preferences.h>

namespace {
    Preferences prefs;
    const uint16_t SETTINGS_VERSION = 1;

    void setPreset(Preset& p, const char* name, uint16_t dose, uint16_t yld,
                   uint8_t target, uint8_t green, uint8_t orange) {
        strlcpy(p.name, name, sizeof(p.name));
        p.doseDg = dose;
        p.yieldDg = yld;
        p.targetS = target;
        p.greenEndS = green;
        p.orangeEndS = orange;
    }
}

namespace Store {

Settings s;
Counters c;

void defaults() {
    memset(&s, 0, sizeof(s));
    s.vibThresh = DEF_VIB_THRESH;
    s.startDebounceMs = DEF_START_DEBOUNCE_MS;
    s.stopDelayMs = DEF_STOP_DELAY_MS;
    s.flushUnderS = DEF_FLUSH_UNDER_S;
    s.alertS = DEF_ALERT_S;
    s.pumpFilter = 0;
    s.pumpRatioMin = 0.25f;
    s.pumpHz = DEF_PUMP_HZ;
    s.theme = 1;
    s.rotation = DEF_ROTATION;
    s.panel = DEF_PANEL;
    s.swapRB = 0;
    s.invert = 0;
    s.brightness = DEF_BRIGHTNESS;
    s.nightDim = DEF_NIGHT_DIM;
    s.nightFrom = DEF_NIGHT_FROM;
    s.nightTo = DEF_NIGHT_TO;
    s.sleepMin = DEF_SLEEP_MIN;
    s.splash = 1;
    s.vibSource = DEF_VIB_SOURCE;
    s.led = DEF_LED;
    s.ledBright = DEF_LED_BRIGHT;
    s.beep = DEF_BEEP;
    s.autoBright = DEF_AUTO_BRIGHT;
    s.touchCalOk = 0;
    s.warmupMin = DEF_WARMUP_MIN;
    s.backflushEvery = DEF_BACKFLUSH_EVERY;
    s.descaleDays = DEF_DESCALE_DAYS;
    s.gasketDays = DEF_GASKET_DAYS;
    s.preset = 0;
    // Peter's colour zones: green to 20 s, orange to 25 s, red after
    setPreset(s.presets[0], "Espresso", 180, 360, 30, 20, 25);
    setPreset(s.presets[1], "Ristretto", 180, 250, 25, 15, 20);
    setPreset(s.presets[2], "Lungo", 180, 540, 40, 30, 35);
    setPreset(s.presets[3], "Custom", 200, 400, 30, 22, 27);
    strlcpy(s.tz, DEF_TZ, sizeof(s.tz));
    s.notifyReady = 1;
    s.notifyShot = 1;
}

void begin() {
    prefs.begin("e61cyd", false);
    defaults();
    if(prefs.getUShort("ver", 0) == SETTINGS_VERSION &&
       prefs.getBytesLength("set") == sizeof(Settings)) {
        prefs.getBytes("set", &s, sizeof(Settings));
    }
    memset(&c, 0, sizeof(c));
    if(prefs.getBytesLength("cnt") == sizeof(Counters)) {
        prefs.getBytes("cnt", &c, sizeof(Counters));
    }
    // sanity
    if(s.preset >= NUM_PRESETS) s.preset = 0;
    if(s.rotation > 1) s.rotation = 0;
    if(s.panel > 2) s.panel = DEF_PANEL;
    if(s.vibSource > 2) s.vibSource = DEF_VIB_SOURCE;
    if(!(s.vibThresh > 0.005f && s.vibThresh < 50.0f)) s.vibThresh = DEF_VIB_THRESH;
    s.tz[sizeof(s.tz) - 1] = 0;
    s.ntfyTopic[sizeof(s.ntfyTopic) - 1] = 0;
    s.webPass[sizeof(s.webPass) - 1] = 0;
    s.bean[sizeof(s.bean) - 1] = 0;
    s.grind[sizeof(s.grind) - 1] = 0;
}

void save() {
    prefs.putUShort("ver", SETTINGS_VERSION);
    prefs.putBytes("set", &s, sizeof(Settings));
}

void saveCounters() {
    prefs.putBytes("cnt", &c, sizeof(Counters));
}

const Preset& preset() {
    return s.presets[s.preset < NUM_PRESETS ? s.preset : 0];
}

String wifiSsid() { return prefs.getString("ssid", ""); }
String wifiPass() { return prefs.getString("pass", ""); }

void setWifi(const String& ssid, const String& pass) {
    prefs.putString("ssid", ssid);
    prefs.putString("pass", pass);
}

void clearWifi() {
    prefs.remove("ssid");
    prefs.remove("pass");
}

void factoryReset() {
    prefs.clear();
    defaults();
    memset(&c, 0, sizeof(c));
}

}
