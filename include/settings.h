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
    // Shot alert: the screen flashes from this second on (0 = off)
    uint8_t alertSec;
};

/**
 * Display orientation settings, also persisted to flash.
 */
struct DisplaySettings {
    // Manual rotation in degrees: 0, 90, 180 or 270
    uint16_t rotation;
    // 0 = manual rotation, 1 = auto-orient (direction A), 2 = auto-orient (direction B)
    uint8_t autoMode;
    // Auto-orient calibration: the rotation that looked right ...
    uint8_t refValid;
    uint16_t refRotation;
    // ... and the gravity angle (degrees, in the IMU X/Y plane) measured at that moment
    float refAngle;
};

namespace Settings {
    // Allowed ranges (also used to validate data read from flash / serial)
    constexpr float VIB_THRESH_MIN = 0.02f;
    constexpr float VIB_THRESH_MAX = 5.0f;
    constexpr uint16_t START_DEBOUNCE_MIN_MS = 0;
    constexpr uint16_t START_DEBOUNCE_MAX_MS = 10000;
    constexpr uint16_t STOP_DELAY_MIN_MS = 200;
    constexpr uint16_t STOP_DELAY_MAX_MS = 10000;
    constexpr uint8_t ZONE_MIN_SEC = 5;
    constexpr uint8_t ZONE_MAX_SEC = 60;
    // Shot alert range (0 = off)
    constexpr uint8_t ALERT_MIN_SEC = 10;
    constexpr uint8_t ALERT_MAX_SEC = 60;

    // Active settings
    extern ShotSettings current;
    extern DisplaySettings display;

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
     * Resets the display settings to the defaults (ROTATION from config.h, no auto-orient).
     */
    void resetDisplayDefaults();

    /**
     * Clamps all active settings into their allowed ranges.
     */
    void clamp();

    /**
     * Prints the active settings to the serial port.
     */
    void print();

    /**
     * Boot logo splash on/off. Kept in its own bytes after the settings
     * block, so it needs no settings version change and survives "defaults".
     * Saved straight away.
     */
    bool splashEnabled();
    void setSplash(bool on);
}

#endif
