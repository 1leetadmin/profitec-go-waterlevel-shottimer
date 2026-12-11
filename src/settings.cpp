#include <settings.h>
#include <config.h>
#include <Arduino.h>
#include <EEPROM.h>

// Layout of the settings block in the emulated EEPROM (last flash sector)
namespace {
    constexpr uint32_t SETTINGS_MAGIC = 0x53313645;  // "E61S"
    constexpr uint8_t SETTINGS_VERSION = 1;
    constexpr size_t EEPROM_SIZE = 256;

    struct StoredSettings {
        uint32_t magic;
        uint8_t version;
        ShotSettings data;
        uint32_t checksum;
    };

    uint32_t checksum(const ShotSettings& s) {
        // Simple FNV-1a over the raw bytes
        const uint8_t* p = reinterpret_cast<const uint8_t*>(&s);
        uint32_t h = 2166136261u;
        for(size_t i = 0; i < sizeof(ShotSettings); i++) {
            h ^= p[i];
            h *= 16777619u;
        }
        return h;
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
    DEFAULT_STOP_DELAY_MS
};

void resetDefaults() {
    current.vibThresh = DEFAULT_VIB_THRESH;
    current.startDebounceMs = DEFAULT_START_DEBOUNCE_MS;
    current.stopDelayMs = DEFAULT_STOP_DELAY_MS;
}

void clamp() {
    if(!(current.vibThresh >= VIB_THRESH_MIN)) current.vibThresh = VIB_THRESH_MIN;  // also catches NaN
    if(current.vibThresh > VIB_THRESH_MAX) current.vibThresh = VIB_THRESH_MAX;
    if(current.startDebounceMs > START_DEBOUNCE_MAX_MS) current.startDebounceMs = START_DEBOUNCE_MAX_MS;
    if(current.stopDelayMs < STOP_DELAY_MIN_MS) current.stopDelayMs = STOP_DELAY_MIN_MS;
    if(current.stopDelayMs > STOP_DELAY_MAX_MS) current.stopDelayMs = STOP_DELAY_MAX_MS;
}

bool load() {
    ensureEeprom();
    StoredSettings stored;
    EEPROM.get(0, stored);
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
}

}
