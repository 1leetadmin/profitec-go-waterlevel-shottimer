#ifndef _BUTTONS_H
#define _BUTTONS_H

/**
 * Buttons: the onboard BOOT button plus up to two optional external
 * panel buttons (see "External buttons" in config.h and doc/BUTTONS.md).
 *
 *   Button A (EXT_BUTTON_A_PIN) does exactly what BOOT does, so BOOT keeps
 *   working and nothing changes if no button is fitted.
 *   Button B (EXT_BUTTON_B_PIN, optional) is a dedicated menu button:
 *   tap it to open the settings menu, and inside the menu tap it to go to
 *   the next setting (save after the last one).
 *
 * External buttons are debounced. A falling edge is also latched by an
 * interrupt, so a quick tap is not lost while the main loop is busy
 * sampling the IMU.
 */
namespace Buttons {
    /** Sets up the GPIOs. Call once early in setup(). */
    void init();

    /** True while BOOT or external button A is pressed (debounced). */
    bool aPressed();

    /** True while external button B is pressed (debounced). */
    bool bPressed();

    /** Waits until all buttons (and the encoder push switch) are released. */
    void waitRelease();
}

#endif
