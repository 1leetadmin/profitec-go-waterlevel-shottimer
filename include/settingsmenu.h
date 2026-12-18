#ifndef _SETTINGSMENU_H
#define _SETTINGSMENU_H

/**
 * On-device settings menu driven by the BOOT button of the RP2040-LCD-1.28.
 *
 *   tap BOOT   -> next value for the current setting (wraps around)
 *   hold BOOT  -> next setting; after the last one, save and exit
 *   tap button B (optional external) -> next setting, same as holding BOOT
 *   no press for SETTINGS_MENU_TIMEOUT_MS -> exit without saving
 *
 * Pages: threshold, start delay, stop delay, green until, orange until,
 * ring full at, theme.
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
     * Runs the menu until the user saves or it times out.
     * Expects a cleared, lit display. Leaves the display cleared.
     */
    void run();
}

#endif
