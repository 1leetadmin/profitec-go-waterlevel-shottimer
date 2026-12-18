#include <settings.h>
#include <config.h>
#include <Arduino.h>
#include <EEPROM.h>
#include <themes.h>
#include <string.h>

// Layout of the settings block in the emulated EEPROM (last flash sector)
namespace {
    constexpr uint32_t SETTINGS_MAGIC = 0x53313645;  // "E61S"
    constexpr uint8_t SETTINGS_VERSION = 2;
    constexpr size_t EEPROM_SIZE = 256;

    struct StoredSettings {
        uint32_t magic;
        uint8_t version;
        ShotSettings data;
        uint32_t checksum;
    };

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

    uint32_t checksum(const ShotSettings& s) {
        return fnv1a(&s, sizeof(s));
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
    DEFAULT_THEME
};

void resetDefaults() {
    current.vibThresh = DEFAULT_VIB_THRESH;
    current.startDebounceMs = DEFAULT_START_DEBOUNCE_MS;
    current.stopDelayMs = DEFAULT_STOP_DELAY_MS;
    current.greenEndSec = DEFAULT_GREEN_END_SEC;
    current.orangeEndSec = DEFAULT_ORANGE_END_SEC;
    current.targetSec = DEFAULT_TARGET_SEC;
    current.theme = DEFAULT_THEME;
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
        if(old.checksum == fnv1a(&old.data, sizeof(old.data))) {
            current.vibThresh = old.data.vibThresh;
            current.startDebounceMs = old.data.startDebounceMs;
            current.stopDelayMs = old.data.stopDelayMs;
            clamp();
            return true;
        }
        return false;
    }
    if(stored.magic != SETTINGS_MAGIC
       || stored.version != SETTINGS_VERSION
       || stored.checksum != checksum(stored.data)) {
        resetDefaults();
        return false;
    }
    current = stored.data;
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
    stored.data = current;
    stored.checksum = checksum(current);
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
}

}
