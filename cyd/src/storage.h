// Files: the last shot recordings (vibration graph of each run) in the
// ESP32's own flash (LittleFS), and, when a microSD card is fitted, a
// shot log and every recording on the card too.
// microSD on the CYD: VSPI SCK 18, MISO 19, MOSI 23, CS 5 (the touch screen
// is read without the SPI hardware so the card can have it).
#pragma once
#include <Arduino.h>
#include "shot.h"
#include <FS.h>

namespace Storage {
    void begin();
    // Save one run's recording (10 values per second). Returns its number
    // (0 = not saved, e.g. too short).
    uint16_t saveRun(const ShotRecord& r, const uint16_t* lvl, const uint8_t* rat, int n);
    // Append the shot to the card's shots.csv (if a card is fitted and on)
    void logShot(const ShotRecord& r);
    // Read a recording back. lvl/rat must hold max values. false = not found.
    bool readRun(uint16_t id, uint16_t* lvl, uint8_t* rat, int& n, int max);
    bool sdPresent();
    bool sdRetry();           // a card may have been put in: try again
    fs::FS* disk();           // where looks go: the card, else the flash, else nullptr
    bool makeRoom(size_t bytes);   // in the flash, by dropping the oldest recordings
    String sdInfo();          // "7.4 GB card, 12 MB used" / "no card"
    String flashInfo();       // "18 recordings, 61 of 128 KB"
    // Stream a card file to the web (shots.csv); false = no card / no file
    bool sdOpen(const char* path, fs::File& out);
    void clearRuns();
}
