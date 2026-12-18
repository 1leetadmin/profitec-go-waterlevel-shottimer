#ifndef _SETTINGSMENU_H
#define _SETTINGSMENU_H

/**
 * On-device settings menu driven by the BOOT button of the RP2040-LCD-1.28
 * (plus the optional external buttons and rotary encoder).
 *
 *   tap BOOT          -> next value for the current setting (wraps around)
 *   hold BOOT ~1 s    -> next setting; after the last one, save and exit
 *   hold BOOT 2.5 s   -> save and exit from any page
 *   tap button B (optional external) -> next setting
 *   turn the encoder (optional) -> change the value up or down
 *   push the encoder -> next setting, hold it 1 s -> save and exit
 *   no press for SETTINGS_MENU_TIMEOUT_MS -> exit without saving
 *
 * Pages: rotation, theme, threshold, alert at, start delay, stop delay,
 * green until, orange until, ring full at.
 *
 * The threshold page shows the live vibration level so the threshold can be
 * set with the pump running (green = above threshold).
 */
namespace SettingsMenu {
    /**
     * True while BOOT or external button A is pressed.
     */
    bool buttonPressed();

    /**
     * Samples the button and remembers a press, so a short tap is not lost
     * while the main loop is busy (called during IMU sampling).
     */
    void sampleButton();

    /**
     * True (once) if a press was seen by sampleButton() since the last call.
     */
    bool takeLatchedPress();

    /**
     * Runs the menu until the user saves or it times out.
     * Expects a cleared, lit display. Leaves the display cleared.
     */
    void run();
}

#endif
