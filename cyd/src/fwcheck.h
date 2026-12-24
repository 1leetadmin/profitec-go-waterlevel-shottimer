// Checks an uploaded firmware file while it streams in, so firmware for a
// different board can't be installed by mistake.
// Every CYD build (cyd-r1 onwards) contains the name of its settings store,
// "e61cyd"; the ST7735 build ("e61") and other ESP32 programs don't.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

class FwCheck {
public:
    enum Result { OK, EMPTY, NOT_APP, WRONG_BOARD };

    void reset() { total = 0; first = 0; found = false; tailN = 0; }

    void feed(const uint8_t* d, size_t n) {
        if(!n) return;
        if(total == 0) first = d[0];
        total += n;
        if(found) return;
        // the name may be split over two chunks: check the seam first
        uint8_t seam[2 * (LEN - 1)];
        size_t head = n < LEN - 1 ? n : LEN - 1;
        memcpy(seam, tail, tailN);
        memcpy(seam + tailN, d, head);
        found = has(seam, tailN + head) || has(d, n);
        // remember the last LEN-1 bytes seen
        if(n >= LEN - 1) {
            memcpy(tail, d + n - (LEN - 1), LEN - 1);
            tailN = LEN - 1;
        } else {
            size_t all = tailN + n, keep = all < LEN - 1 ? all : LEN - 1;
            memmove(tail, seam + all - keep, keep);
            tailN = keep;
        }
    }

    // An app image starts with 0xE9; the "-full.bin" USB file does not.
    bool startsLikeApp() const { return total > 0 && first == 0xE9; }

    Result result() const {
        if(total == 0) return EMPTY;
        if(!startsLikeApp()) return NOT_APP;
        return found ? OK : WRONG_BOARD;
    }

    static const char* message(Result r) {
        switch(r) {
            case EMPTY: return "No firmware received";
            case NOT_APP: return "Not a Wi-Fi update file. Pick the one ending in -cyd-ota.bin (the -full.bin file is for USB).";
            case WRONG_BOARD: return "This firmware is for a different board. Pick e61-shottimer-cyd-ota.bin.";
            default: return "OK";
        }
    }

private:
    static const size_t LEN = 6;
    static bool has(const uint8_t* d, size_t n) {
        for(size_t i = 0; i + LEN <= n; i++)
            if(d[i] == 'e' && memcmp(d + i, "e61cyd", LEN) == 0) return true;
        return false;
    }
    size_t total = 0;
    uint8_t first = 0;
    bool found = false;
    uint8_t tail[LEN - 1] = {};
    size_t tailN = 0;
};
