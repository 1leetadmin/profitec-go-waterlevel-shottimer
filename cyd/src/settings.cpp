#include "settings.h"
#include "config.h"
#include <Preferences.h>
#include <esp_random.h>
#include <esp_mac.h>
#include <time.h>
#include <stddef.h>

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
void newFieldsR5();
void newFieldsR7();
void newFieldsLooks();

void newFieldsR5() {
    s.profile = 0;
    for(int i = 0; i < NUM_PROFILES; i++) {
        Profile& p = s.prof[i];
        memset(&p, 0, sizeof(p));
        strlcpy(p.name, i == 0 ? "Rocket" : "VBM", sizeof(p.name));
        p.vibThresh = s.vibThresh;
        p.pumpRatioMin = s.pumpRatioMin;
        p.pumpFilter = s.pumpFilter;
    }
    s.stopPct = 70;
    s.grinderLvl = 0;
    s.baseline = 0; s.baselineN = 0;
    s.driftWarn = 1;
    s.digitSize = 0;
    s.countdown = 0;
    s.preBeepS = 3;
    s.resultHoldS = 0;
    s.coolFlushS = 5;
    s.bfCycles = 5;
    s.bfOnS = 10;
    s.bfOffS = 10;
    s.setupAdvanced = 0;
    memset(s.bags, 0, sizeof(s.bags));
    s.activeBag = 255;
    // random hotspot password, no look-alike characters
    const char* chars = "abcdefghjkmnpqrstuvwxyz23456789";
    for(int i = 0; i < 8; i++) s.apPass[i] = chars[esp_random() % strlen(chars)];
    s.apPass[8] = 0;
    s.mqttOn = 0;
    s.mqttHost[0] = 0;
    s.mqttPort = 1883;
    s.mqttUser[0] = 0;
    s.mqttPass[0] = 0;
    s.sdLog = 1;
    newFieldsR7();
}

void newFieldsR7() {
    s.shotFace = 0;
    s.targetFlash = 0;
    s.showLast = 1;
    s.showBest = 1;
    s.firstRunDone = 0;
    s.homeClock = s.homeLast = s.homeBeans = s.homeButtons = s.homeStatus = 1;
    s.bigText = 0;
    s.idleMode = 1;
    s.idleMin = 5;
    s.wipeLockS = 30;
    newFieldsLooks();
}

void newFieldsLooks() {
    s.look = 0;
    strlcpy(s.libUrl, DEF_LIB_URL, sizeof(s.libUrl));
    s.libCode[0] = 0;
}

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
    // cyd-r4
    s.zoneStyle = 0;
    s.zoneWindowS = 3;
    s.maxShotS = 60;
    s.learnRefill = 1;
    // cyd-r5
    newFieldsR5();
}

namespace {
    // Load a saved blob into dst, which already holds defaults. Older (shorter)
    // blobs fill the start of the struct; the newer fields keep their defaults.
    void loadPrefix(const char* key, void* dst, size_t size) {
        size_t len = prefs.getBytesLength(key);
        if(len == 0) return;
        uint8_t* tmp = (uint8_t*)malloc(len);
        if(!tmp) return;
        if(prefs.getBytes(key, tmp, len) == len) memcpy(dst, tmp, min(len, size));
        free(tmp);
    }
}

void begin() {
    prefs.begin("e61cyd", false);
    defaults();
    uint16_t ver = prefs.getUShort("ver", 0);
    size_t savedLen = prefs.getBytesLength("set");
    if(ver >= 1 && savedLen > 0) loadPrefix("set", &s, sizeof(Settings));
    // Settings saved by cyd-r3/r4 end before the r5 fields: those got
    // defaults above, but the profiles must start from the saved calibration.
    if(savedLen && savedLen <= offsetof(Settings, profile)) {
        newFieldsR5();
        s.prof[0].shotLvl = s.shotLvl; s.prof[0].shotLvlN = s.shotLvlN;
        s.prof[0].refillLvl = s.refillLvl; s.prof[0].refillLvlN = s.refillLvlN;
    }
    if(savedLen && savedLen > offsetof(Settings, profile) && savedLen <= offsetof(Settings, shotFace)) newFieldsR7();
    // `look` may sit in what used to be padding at the end, so compare with the field after it
    if(savedLen && savedLen > offsetof(Settings, shotFace) && savedLen <= offsetof(Settings, libUrl)) newFieldsLooks();
    memset(&c, 0, sizeof(c));
    loadPrefix("cnt", &c, sizeof(Counters));
    if(savedLen && savedLen != sizeof(Settings)) {
        Serial.printf("Settings migrated (%u -> %u bytes)\r\n", (unsigned)savedLen, (unsigned)sizeof(Settings));
        save();
    }
    // sanity
    if(s.preset >= NUM_PRESETS) s.preset = 0;
    if(s.rotation > 1) s.rotation = 0;
    if(s.panel > 2) s.panel = DEF_PANEL;
    if(!(s.vibThresh > 0.005f && s.vibThresh < 50.0f)) s.vibThresh = DEF_VIB_THRESH;
    s.tz[sizeof(s.tz) - 1] = 0;
    s.ntfyTopic[sizeof(s.ntfyTopic) - 1] = 0;
    s.webPass[sizeof(s.webPass) - 1] = 0;
    s.bean[sizeof(s.bean) - 1] = 0;
    s.grind[sizeof(s.grind) - 1] = 0;
    if(s.zoneStyle > 1) s.zoneStyle = 0;
    if(s.profile >= NUM_PROFILES) s.profile = 0;
    for(int i = 0; i < NUM_PROFILES; i++) s.prof[i].name[sizeof(s.prof[i].name) - 1] = 0;
    if(s.stopPct < 30 || s.stopPct > 100) s.stopPct = 70;
    if(s.activeBag >= NUM_BAGS) s.activeBag = 255;
    for(int i = 0; i < NUM_BAGS; i++) { s.bags[i].name[23] = 0; s.bags[i].roaster[15] = 0; }
    s.apPass[sizeof(s.apPass) - 1] = 0;
    if(strlen(s.apPass) < 8) strlcpy(s.apPass, AP_PASS, sizeof(s.apPass));
    s.mqttHost[sizeof(s.mqttHost) - 1] = 0;
    s.mqttUser[sizeof(s.mqttUser) - 1] = 0;
    s.mqttPass[sizeof(s.mqttPass) - 1] = 0;
    if(!s.mqttPort) s.mqttPort = 1883;
    if(s.coolFlushS == 0) s.coolFlushS = 5;
    if(s.shotFace > 2) s.shotFace = 0;
    if(s.idleMode > 2) s.idleMode = 0;
    if(s.idleMin == 0) s.idleMin = 5;
    if(s.wipeLockS < 10) s.wipeLockS = 30;
    s.libUrl[sizeof(s.libUrl) - 1] = 0;
    if(!s.libUrl[0]) strlcpy(s.libUrl, DEF_LIB_URL, sizeof(s.libUrl));
    s.libCode[sizeof(s.libCode) - 1] = 0;
    if(s.bfCycles == 0) s.bfCycles = 5;
    if(s.zoneWindowS > 15) s.zoneWindowS = 3;
    if(!(s.shotLvl >= 0 && s.shotLvl < 100)) { s.shotLvl = 0; s.shotLvlN = 0; }
    if(!(s.refillLvl >= 0 && s.refillLvl < 100)) { s.refillLvl = 0; s.refillLvlN = 0; }
}

int zoneOf(float t) {
    const Preset& p = preset();
    if(s.zoneStyle == 1) {
        if(t < p.greenEndS) return 0;
        if(t < p.orangeEndS) return 1;
        return 2;
    }
    // around the target: green, then orange from (target - window) to
    // (target + window), the "stop now" zone; red only once it overruns
    float w = s.zoneWindowS;
    if(t < p.targetS - w) return 0;
    if(t <= p.targetS + w) return 1;
    return 2;
}

void storeProfile() {
    Profile& p = s.prof[s.profile];
    p.vibThresh = s.vibThresh;
    p.pumpRatioMin = s.pumpRatioMin;
    p.pumpFilter = s.pumpFilter;
    p.shotLvl = s.shotLvl; p.shotLvlN = s.shotLvlN;
    p.refillLvl = s.refillLvl; p.refillLvlN = s.refillLvlN;
    p.baseline = s.baseline; p.baselineN = s.baselineN;
}

void switchProfile(uint8_t i) {
    if(i >= NUM_PROFILES || i == s.profile) return;
    storeProfile();
    s.profile = i;
    const Profile& p = s.prof[i];
    if(p.vibThresh > 0.005f) s.vibThresh = p.vibThresh;
    if(p.pumpRatioMin > 0) s.pumpRatioMin = p.pumpRatioMin;
    s.pumpFilter = p.pumpFilter;
    s.shotLvl = p.shotLvl; s.shotLvlN = p.shotLvlN;
    s.refillLvl = p.refillLvl; s.refillLvlN = p.refillLvlN;
    s.baseline = p.baseline; s.baselineN = p.baselineN;
}

const char* machineName() { return s.prof[s.profile].name; }

String hostName() {
    String h = "e61-";
    for(const char* c = machineName(); *c; c++) {
        char ch = tolower(*c);
        if(isalnum((unsigned char)ch)) h += ch;
    }
    if(h.length() == 4) h += "timer";
    return h;
}

String apSsid() {
    uint8_t mac[6];
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    char b[32];
    snprintf(b, sizeof(b), "E61-%s-%02X%02X", machineName(), mac[4], mac[5]);
    return b;
}

const Bag* bag() {
    if(s.activeBag >= NUM_BAGS || !s.bags[s.activeBag].name[0]) return nullptr;
    return &s.bags[s.activeBag];
}

int daysOffRoast() {
    const Bag* b = bag();
    if(!b || !b->roastEpoch || time(nullptr) < 1700000000) return -1;
    long d = (long)(time(nullptr) - (time_t)b->roastEpoch) / 86400;
    return d < 0 ? 0 : (int)d;
}

int resultZoneOf(float t) {
    if(s.zoneStyle == 1) return zoneOf(t);
    const Preset& p = preset();
    float d = fabsf(t - p.targetS), w = max(1, (int)s.zoneWindowS);
    if(d <= w) return 0;
    if(d <= 2 * w) return 1;
    return 2;
}

void save() {
    storeProfile();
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
