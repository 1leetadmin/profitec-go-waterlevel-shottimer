// Screen looks as files: added, ticked and deleted on the web page without
// flashing. They live on the microSD card, or, with no card, in the little
// room the timer has itself (one or two small looks).
//
// A look file (.e61look) is LookHead followed by its picture (PNG or JPEG,
// only for the web page) and its drawing data. The same 64 bytes are read by
// the online library (library/src/look.js).
#pragma once
#include <Arduino.h>
#include <FS.h>

struct LookHead {
    char magic[4];          // "E61L"
    uint8_t ver;            // 1
    uint8_t flags;
    uint16_t num;           // look number, 1..65535
    char name[24];
    uint32_t size;          // whole file
    uint32_t crc;           // CRC-32 of everything after these 64 bytes
    uint32_t picOff, picLen;
    uint32_t dataOff, dataLen;
    uint8_t spare[8];
};
static_assert(sizeof(LookHead) == 64, "look file header");

namespace Looks {
    const int MAX = 60;
    struct Entry { uint16_t num; bool on; uint32_t size; uint32_t crc; char name[25]; };

    void begin();                       // after Storage::begin()
    bool rescan();                      // look for a card again; true = card found
    int count();
    const Entry& at(int i);             // sorted by number
    const Entry* find(uint16_t num);
    bool onCard();
    String room();                      // "3 looks, 7.4 GB card ..." for the web page

    String setOn(uint16_t num, bool on);    // "" = done, else what went wrong
    String remove(uint16_t num);
    bool open(uint16_t num, fs::File& f, LookHead& h);   // header checked
    bool verify(uint16_t num);          // reads the whole file against its CRC

    // upload in pieces; the old file stays until the new one has been checked
    String uploadBegin(size_t about);
    String uploadWrite(const uint8_t* d, size_t n);
    String uploadEnd(uint16_t& num);
    void uploadAbort();
}
