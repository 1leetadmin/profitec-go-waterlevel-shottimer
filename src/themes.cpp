#include <themes.h>
#include <settings.h>
#include <display.h>

// Extra RGB565 colours
#define ORANGE      0xFD20
#define NIGHT_GREEN 0x0320
#define NIGHT_AMBER 0x9A00
#define NIGHT_RED   0x8000

namespace {
    const Theme THEMES[] = {
        // name      ring   width ticks  colorDigits  green / orange / red             digits   bright
        { "Classic", true,  15,   false, false, { GREEN,       ORANGE,      RED       }, WHITE,       100 },
        { "Zones",   true,  15,   true,  true,  { GREEN,       ORANGE,      RED       }, WHITE,       100 },
        { "Digits",  false, 15,   false, true,  { GREEN,       ORANGE,      RED       }, WHITE,       100 },
        { "Night",   true,  6,    true,  true,  { NIGHT_GREEN, NIGHT_AMBER, NIGHT_RED }, NIGHT_AMBER, 25  },
        { "Mono",    true,  8,    true,  false, { WHITE,       WHITE,       WHITE     }, WHITE,       100 },
    };
}

namespace Themes {

const uint8_t COUNT = sizeof(THEMES) / sizeof(THEMES[0]);

const Theme& get(uint8_t index) {
    return THEMES[index < COUNT ? index : 0];
}

const Theme& active() {
    return get(Settings::current.theme);
}

uint8_t zoneFor(uint16_t second) {
    if(second < Settings::current.greenEndSec) return 0;
    if(second < Settings::current.orangeEndSec) return 1;
    return 2;
}

}
