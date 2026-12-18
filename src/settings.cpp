#include <settings.h>
#include <config.h>
#include <Arduino.h>
#include <EEPROM.h>
#include <themes.h>
#include <string.h>

// Layout of the settings block in the emulated EEPROM (last flash sector)
namespace {
    constexpr uint32_t SETTINGS_MAGIC = 0x53313645;  // "E61S"
    constexpr uint8_t SETTINGS_VERSION = 4;
    constexpr size_t EEPROM_SIZE = 256;
    // Splash flag lives at the end of the EEPROM area, away from the
    // settings block: a marker byte plus the value (no marker = on)
    constexpr int SPLASH_ADDR = EEPROM_SIZE - 2;
    constexpr uint8_t SPLASH_MARK = 0x5A;

    struct Payload {
        ShotSettings shot;
        DisplaySettings display;
    };

    struct StoredSettings {
        uint32_t magic;
        uint8_t version;
        Payload data;
        uint32_t checksum;
    };

    // Version 2/3 shot settings (no shot alert yet)
    struct ShotSettingsV2 {
        float vibThresh;
        uint16_t startDebounceMs;
        uint16_t stopDelayMs;
        uint8_t greenEndSec;
        uint8_t orangeEndSec;
        uint8_t targetSec;
        uint8_t theme;
    };

    // Version 3 layout (v2 shot settings + display settings)
    struct PayloadV3 {
        ShotSettingsV2 shot;
        DisplaySettings display;
    };
    struct StoredSettingsV3 {
        uint32_t magic;
        uint8_t version;
        PayloadV3 data;
        uint32_t checksum;
    };

    // Version 2 layout (shot settings incl. zones/theme, no display settings)
    struct StoredSettingsV2 {
        uint32_t magic;
        uint8_t version;
        ShotSettingsV2 data;
        uint32_t checksum;
    };

    // Copies older shot settings over the defaults (alert stays at default)
    void applyV2(const ShotSettingsV2& old, ShotSettings& out) {
        out.vibThresh = old.vibThresh;
        out.startDebounceMs = old.startDebounceMs;
        out.stopDelayMs = old.stopDelayMs;
        out.greenEndSec = old.greenEndSec;
        out.orangeEndSec = old.orangeEndSec;
        out.targetSec = old.targetSec;
        out.theme = old.theme;
    }

    // Version 1 layout (shot detection only), kept so an update keeps the
    // user's tuned values
    struct ShotSettingsV1 {
        float vibThresh;
        uint16_t startDebounceMs;
        uint16_t stopDelayMs;
    };
    struct StoredSettingsV1 {
        uint32_t magic;
        uint8_t version;
        ShotSettingsV1 data;
        uint32_t checksum;
    };

    uint32_t fnv1a(const void* data, size_t len) {
        // Simple FNV-1a over the raw bytes
        const uint8_t* p = reinterpret_cast<const uint8_t*>(data);
        uint32_t h = 2166136261u;
        for(size_t i = 0; i < len; i++) {
            h ^= p[i];
            h *= 16777619u;
        }
        return h;
    }

    uint32_t checksum(const Payload& s) {
        return fnv1a(&s, sizeof(s));
    }

    uint16_t normRotation(int r) {
        r %= 360;
        if(r < 0) r += 360;
        return (uint16_t)(((r + 45) / 90 % 4) * 90);
    }

    bool eepromStarted = false;

    void ensureEeprom() {
        if(!eepromStarted) {
            EEPROM.begin(EEPROM_SIZE);
            eepromStarted = true;
        }
    }
}

namespace Settings {

ShotSettings current = {
    DEFAULT_VIB_THRESH,
    DEFAULT_START_DEBOUNCE_MS,
    DEFAULT_STOP_DELAY_MS,
    DEFAULT_GREEN_END_SEC,
    DEFAULT_ORANGE_END_SEC,
    DEFAULT_TARGET_SEC,
    DEFAULT_THEME,
    DEFAULT_ALERT_SEC
};

DisplaySettings display = {
    ROTATION, 0, 0, ROTATION, 0.0f
};

void resetDisplayDefaults() {
    display.rotation = ROTATION;
    display.autoMode = 0;
    display.refValid = 0;
    display.refRotation = ROTATION;
    display.refAngle = 0.0f;
}

void resetDefaults() {
    current.vibThresh = DEFAULT_VIB_THRESH;
    current.startDebounceMs = DEFAULT_START_DEBOUNCE_MS;
    current.stopDelayMs = DEFAULT_STOP_DELAY_MS;
    current.greenEndSec = DEFAULT_GREEN_END_SEC;
    current.orangeEndSec = DEFAULT_ORANGE_END_SEC;
    current.targetSec = DEFAULT_TARGET_SEC;
    current.theme = DEFAULT_THEME;
    current.alertSec = DEFAULT_ALERT_SEC;
}

void clamp() {
    if(!(current.vibThresh >= VIB_THRESH_MIN)) current.vibThresh = VIB_THRESH_MIN;  // also catches NaN
    if(current.vibThresh > VIB_THRESH_MAX) current.vibThresh = VIB_THRESH_MAX;
    if(current.startDebounceMs > START_DEBOUNCE_MAX_MS) current.startDebounceMs = START_DEBOUNCE_MAX_MS;
    if(current.stopDelayMs < STOP_DELAY_MIN_MS) current.stopDelayMs = STOP_DELAY_MIN_MS;
    if(current.stopDelayMs > STOP_DELAY_MAX_MS) current.stopDelayMs = STOP_DELAY_MAX_MS;
    // Zones must be in order: green end < orange end <= target
    if(current.targetSec < ZONE_MIN_SEC + 1) current.targetSec = ZONE_MIN_SEC + 1;
    if(current.targetSec > ZONE_MAX_SEC) current.targetSec = ZONE_MAX_SEC;
    if(current.orangeEndSec > current.targetSec) current.orangeEndSec = current.targetSec;
    if(current.orangeEndSec < ZONE_MIN_SEC + 1) current.orangeEndSec = ZONE_MIN_SEC + 1;
    if(current.greenEndSec >= current.orangeEndSec) current.greenEndSec = current.orangeEndSec - 1;
    if(current.greenEndSec < ZONE_MIN_SEC) current.greenEndSec = ZONE_MIN_SEC;
    if(current.theme >= Themes::COUNT) current.theme = 0;
    if(current.alertSec != 0 && current.alertSec < ALERT_MIN_SEC) current.alertSec = ALERT_MIN_SEC;
    if(current.alertSec > ALERT_MAX_SEC) current.alertSec = ALERT_MAX_SEC;
    display.rotation = normRotation(display.rotation);
    display.refRotation = normRotation(display.refRotation);
    if(display.autoMode > 2) display.autoMode = 0;
    if(display.refValid > 1) display.refValid = 0;
    if(!(display.refAngle >= -360.0f && display.refAngle <= 360.0f)) {  // also catches NaN
        display.refAngle = 0.0f;
        display.refValid = 0;
    }
}

bool load() {
    ensureEeprom();
    StoredSettings stored;
    EEPROM.get(0, stored);
    if(stored.magic == SETTINGS_MAGIC && stored.version == 1) {
        // Older firmware: keep the shot detection values, default the rest
        StoredSettingsV1 old;
        EEPROM.get(0, old);
        resetDefaults();
        resetDisplayDefaults();
        if(old.checksum == fnv1a(&old.data, sizeof(old.data))) {
            current.vibThresh = old.data.vibThresh;
            current.startDebounceMs = old.data.startDebounceMs;
            current.stopDelayMs = old.data.stopDelayMs;
            clamp();
            return true;
        }
        return false;
    }
    if(stored.magic == SETTINGS_MAGIC && stored.version == 2) {
        // Previous firmware without display settings
        StoredSettingsV2 old;
        EEPROM.get(0, old);
        resetDefaults();
        resetDisplayDefaults();
        if(old.checksum == fnv1a(&old.data, sizeof(old.data))) {
            applyV2(old.data, current);
            clamp();
            return true;
        }
        return false;
    }
    if(stored.magic == SETTINGS_MAGIC && stored.version == 3) {
        // Previous firmware without the shot alert: keep everything else
        StoredSettingsV3 old;
        EEPROM.get(0, old);
        resetDefaults();
        resetDisplayDefaults();
        if(old.checksum == fnv1a(&old.data, sizeof(old.data))) {
            applyV2(old.data.shot, current);
            display = old.data.display;
            clamp();
            return true;
        }
        return false;
    }
    if(stored.magic != SETTINGS_MAGIC
       || stored.version != SETTINGS_VERSION
       || stored.checksum != checksum(stored.data)) {
        resetDefaults();
        resetDisplayDefaults();
        return false;
    }
    current = stored.data.shot;
    display = stored.data.display;
    clamp();
    return true;
}

void save() {
    ensureEeprom();
    clamp();
    StoredSettings stored;
    memset(&stored, 0, sizeof(stored));
    stored.magic = SETTINGS_MAGIC;
    stored.version = SETTINGS_VERSION;
    stored.data.shot = current;
    stored.data.display = display;
    stored.checksum = checksum(stored.data);
    EEPROM.put(0, stored);
    EEPROM.commit();
}

void print() {
    Serial.printf("thresh %.2f   (vibration threshold, m/s^2)\r\n", current.vibThresh);
    Serial.printf("start  %u   (start debounce, ms)\r\n", current.startDebounceMs);
    Serial.printf("stop   %u   (stop delay, ms)\r\n", current.stopDelayMs);
    Serial.printf("green  %u   (green until, s)\r\n", current.greenEndSec);
    Serial.printf("orange %u   (orange until, s; red after)\r\n", current.orangeEndSec);
    Serial.printf("target %u   (ring full at, s)\r\n", current.targetSec);
    Serial.printf("theme  %u   (%s)\r\n", current.theme, Themes::get(current.theme).name);
    if(current.alertSec) Serial.printf("alert  %u   (screen flashes from this second)\r\n", current.alertSec);
    else Serial.print("alert  0   (shot alert off)\r\n");
    Serial.printf("splash %s   (logo at power-up)\r\n", splashEnabled() ? "on" : "off");
    if(display.autoMode) {
        Serial.printf("rotate auto%c   (auto-orient; calibrated: %s, ref %u deg at %.0f deg)\r\n",
            display.autoMode == 1 ? 'a' : 'b', display.refValid ? "yes" : "no",
            display.refRotation, display.refAngle);
    } else {
        Serial.printf("rotate %u   (display rotation, deg)\r\n", display.rotation);
    }
}

bool splashEnabled() {
    static_assert(sizeof(StoredSettings) <= (size_t)SPLASH_ADDR, "settings would overwrite the splash flag");
    ensureEeprom();
    if(EEPROM.read(SPLASH_ADDR) != SPLASH_MARK) return true;
    return EEPROM.read(SPLASH_ADDR + 1) != 0;
}

void setSplash(bool on) {
    ensureEeprom();
    EEPROM.write(SPLASH_ADDR, SPLASH_MARK);
    EEPROM.write(SPLASH_ADDR + 1, on ? 1 : 0);
    EEPROM.commit();
}

}
