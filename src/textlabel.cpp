#include <textlabel.h>
#include <graphics.h>
#include <display.h>
#include <Roboto_Light20pt7b.h>
#include <string.h>

TextLabel::TextLabel(uint8_t xCenter, uint8_t yBaseline) :
    _xCenter(xCenter), _yBaseline(yBaseline), _color(0), _hidden(true) {
    _text[0] = '\0';
}

void TextLabel::draw(uint16_t color) {
    int width = 0;
    for(uint8_t i = 0; _text[i] != '\0'; i++) {
        unsigned char c = _text[i];
        if(c >= Roboto_Light20pt7b.first && c <= Roboto_Light20pt7b.last) {
            width += Roboto_Light20pt7bGlyphs[c - Roboto_Light20pt7b.first].xAdvance;
        }
    }
    int x = _xCenter - width / 2;
    if(x < 0) x = 0;
    for(uint8_t i = 0; _text[i] != '\0'; i++) {
        unsigned char c = _text[i];
        if(c < Roboto_Light20pt7b.first || c > Roboto_Light20pt7b.last) continue;
        Graphics::drawChar(x, _yBaseline, c, color,
            &Roboto_Light20pt7b, Roboto_Light20pt7bGlyphs, Roboto_Light20pt7bBitmaps);
        x += Roboto_Light20pt7bGlyphs[c - Roboto_Light20pt7b.first].xAdvance;
    }
}

void TextLabel::show(const char* text, uint16_t color) {
    if(!_hidden && color == _color && strncmp(text, _text, MAX_LEN) == 0) return;
    hide();
    strncpy(_text, text, MAX_LEN);
    _text[MAX_LEN] = '\0';
    _color = color;
    draw(color);
    _hidden = false;
}

void TextLabel::hide() {
    if(_hidden) return;
    draw(BLACK);
    _hidden = true;
}
