// Shows a look file during a shot (lookdraw.h does the drawing).
//
// The chosen look is copied once into the unused end of the flash slot kept for updates and read from
// there, so it needs little memory and keeps working with the card out. The older firmware in that slot
// stays whole. An update may overwrite the copy; it is made again from the card afterwards.
#pragma once
#include <Arduino.h>
#include <TFT_eSPI.h>

namespace LookPlay {
    void loop();                        // copies the chosen look, a little at a time, never during a shot
    void release();                     // before an update: stop using the spare flash
    bool ready();                       // the chosen look can be drawn
    const char* problem();              // why it can't, for the web page ("" = fine or still copying)
    // Draws the current moment straight to the screen, using `buf` (320x240 bytes) for the background.
    // first = nothing of the look is on the screen yet. false = draw the built-in face instead.
    bool draw(TFT_eSPI& tft, uint8_t* buf, bool first);
}
