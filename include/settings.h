#ifndef _SETTINGS_H
#define _SETTINGS_H

#include <stdint.h>

/**
 * Shot detection settings that can be tuned on the device (BOOT button menu)
 * or over USB serial, and are persisted to flash.
 */
struct ShotSettings {
    // Minimum standard deviation of acceleration (m/s^2) on any axis
    // that counts as "pump is running"
    float vibThresh;
    // How long (ms) the vibration has to last before the shot timer starts.
    // Filters out bumps from locking in / removing the portafilter.
    uint16_t startDebounceMs;
    // How long (ms) the vibration has to be gone before the shot is
    // considered finished. Bridges short dips in the pump signal.
    uint16_t stopDelayMs;
    // Shot colour zones (whole seconds): green until greenEndSec,
    // orange until orangeEndSec, red after that. The ring is full at
    // targetSec.
    uint8_t greenEndSec;
    uint8_t orangeEndSec;
    uint8_t targetSec;
    // Index of the active UI theme (see themes.h)
    uint8_t theme;
};

namespace Settings {
    // Allowed ranges (also used to validate data read from flash / serial)
    constexpr float VIB_THRESH_MIN = 0.05f;
    constexpr float VIB_THRESH_MAX = 5.0f;
    constexpr uint16_t START_DEBOUNCE_MIN_MS = 0;
    constexpr uint16_t START_DEBOUNCE_MAX_MS = 10000;
    constexpr uint16_t STOP_DELAY_MIN_MS = 200;
    constexpr uint16_t STOP_DELAY_MAX_MS = 10000;
    constexpr uint8_t ZONE_MIN_SEC = 5;
    constexpr uint8_t ZONE_MAX_SEC = 60;

    // Active settings
    extern ShotSettings current;

    /**
     * Loads settings from flash. Falls back to the defaults from config.h
     * if nothing valid is stored.
     * Returns true if stored settings were found.
     */
    bool load();

    /**
     * Writes the active settings to flash.
     */
    void save();

    /**
     * Resets the active settings to the defaults from config.h (not saved).
     */
    void resetDefaults();

    /**
     * Clamps all active settings into their allowed ranges.
     */
    void clamp();

    /**
     * Prints the active settings to the serial port.
     */
    void print();
}

#endif
