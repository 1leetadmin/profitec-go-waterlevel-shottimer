#ifndef _TEXTLABEL_H
#define _TEXTLABEL_H

#include <stdint.h>

/**
 * A single line of horizontally centered text (Roboto Light 20pt).
 * Remembers what it drew so it can erase itself by redrawing in black.
 */
class TextLabel {
private:
    static const uint8_t MAX_LEN = 20;
    uint8_t _xCenter;
    uint8_t _yBaseline;
    char _text[MAX_LEN + 1];
    uint16_t _color;
    bool _hidden;

    void draw(uint16_t color);

public:
    TextLabel(uint8_t xCenter, uint8_t yBaseline);

    /**
     * Shows the given text. Only redraws if text or color changed.
     */
    void show(const char* text, uint16_t color);

    /**
     * Erases the label.
     */
    void hide();
};

#endif
