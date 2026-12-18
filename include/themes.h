#ifndef _THEMES_H
#define _THEMES_H

#include <stdint.h>

/**
 * Look-and-feel presets for the shot timer. A theme decides how the shot
 * colour zones (green / orange / red, see Settings) are shown.
 *
 * Switch themes with a short press of BOOT while the screen is on, or pick
 * one in the settings menu / over USB serial ("theme <n>").
 */
struct Theme {
    // Short name shown when switching (keep it under ~8 characters)
    const char* name;
    // Draw the progress ring while timing
    bool showRing;
    // Ring thickness in pixels
    uint8_t ringWidth;
    // Small dots outside the ring that mark where each zone starts
    bool showTicks;
    // Digits take the colour of the current zone (otherwise digitColor)
    bool colorDigits;
    // Colours for the green, orange and red zone (RGB565)
    uint16_t zoneColor[3];
    // Digit / text colour when colorDigits is false, and for idle text
    uint16_t digitColor;
    // Backlight level, 1-100
    uint8_t brightness;
};

namespace Themes {
    extern const uint8_t COUNT;

    /**
     * Returns the theme with the given index (theme 0 if out of range).
     */
    const Theme& get(uint8_t index);

    /**
     * Returns the active theme (Settings::current.theme).
     */
    const Theme& active();

    /**
     * Returns 0 (green), 1 (orange) or 2 (red) for the given whole second,
     * based on the zone limits in Settings::current.
     */
    uint8_t zoneFor(uint16_t second);
}

#endif
