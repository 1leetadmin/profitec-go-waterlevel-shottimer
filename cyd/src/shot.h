// Shot detection, history, stats, quality score and service counters.
#pragma once
#include <Arduino.h>
#include "imu.h"
#include "config.h"

struct ShotRecord {
    uint32_t epoch;        // unix time (0 = clock not set yet)
    uint32_t uptimeS;      // seconds since power-on (when no clock)
    uint16_t durationDs;   // tenths of a second
    uint8_t flush;         // 1 = short pump run (flush / autofill)
    uint8_t score;         // 0..100 (255 = not scored)
    uint8_t preset;
    uint8_t steadiness;    // 0..100
    uint16_t avgVibCenti;  // average vibration level x100
    char bean[24];
    char grind[8];
    // ---- record version 2 (cyd-r5) ----
    uint16_t dripDs;       // first drip at (0 = not marked)
    uint16_t yieldDg;      // weight in the cup, 0.1 g (0 = not entered)
    uint16_t doseDg;       // dose of the recipe at the time
    int16_t roastDays;     // days off roast (-1 = unknown)
    uint16_t traceId;      // vibration recording number (0 = none)
    uint8_t taste;         // 0 not rated, 1 sour, 2 balanced, 3 bitter
    uint8_t flags;         // bit0 manual, bit1 sensor lost, bit2 refill (auto)
    uint8_t profile;
    uint8_t targetS;
};

#define REC_MANUAL 1
#define REC_SENSOR_LOST 2
#define REC_REFILL 4

struct ShotStats {
    int today;             // shots today (needs clock; else since power-on)
    int count;             // shots in history (no flushes)
    float avgS;            // average time of the last 10 shots
    float sdS;             // standard deviation of those (consistency)
    float avgScore;
};

namespace Shot {
    enum State { IDLE, ARMING, RUNNING, RESULT };

    void begin();
    // Feed one 100 ms vibration window. Returns true when a shot or flush ended.
    bool update(const VibWindow& w);
    void tick();                  // call often: ends the result hold time

    State state();
    float elapsedS();             // running time (or final time on RESULT)
    bool lastWasFlush();
    const char* lastKind();       // "Shot", "Flush", "Refill (long run)", ...
    bool takeEnded();             // true once after each finished run
    bool takeSensorLost();        // true once after a shot was closed because
                                  // the sensor stopped sending
    const ShotRecord* last();     // newest record or nullptr
    void dismissResult();
    bool pumpActive();            // vibration counted as pump right now
    uint32_t lastPumpMs();        // millis() of the last pump vibration
    uint32_t lastShotEndMs();     // millis() when the last real shot ended (0 = none)

    // live trace for the graph: values 0..255 (scaled to 4x threshold)
    const uint8_t* trace();
    int traceLen();

    // history: 0 = newest
    int historyCount();
    bool history(int i, ShotRecord& out);
    void clearHistory();
    // raw history for backup / restore
    void historyRaw(const uint8_t*& data, size_t& len, int& head, int& count);
    bool restoreHistory(const uint8_t* data, size_t len, int head, int count);
    void setFlush(int i, bool flush);   // correct a record (and learn from it)
    void remove(int i);                 // delete a record (can be undone once)
    bool undoRemove();                  // put the last deleted record back
    bool canUndo();
    void setTaste(int i, uint8_t taste);
    void setYield(int i, uint16_t yieldDg);
    bool record(int i, ShotRecord*& out);   // direct access (for edits)

    // manual control and first drip
    void manualStart();
    void manualStop();            // also stops an automatic shot early
    bool manual();
    void markDrip();
    float dripS();                // 0 = not marked
    bool driftWarning();          // pump vibration has drifted from normal
    void clearDrift();
    const char* grindHint(const ShotRecord& r);   // "Grind finer" ...

    // full-resolution recording of the current/last run (10 per second)
    int recLen();
    const uint16_t* recLevel();   // vibration x100
    const uint8_t* recRatio();    // pump share 0..255
    ShotStats stats();

    // service reminders
    enum Service { BACKFLUSH, DESCALE, GASKET, NUM_SERVICE };
    const char* serviceName(int i);
    bool serviceDue(int i);
    String serviceStatus(int i);  // e.g. "12 / 50 shots" or "34 days left"
    void serviceDone(int i);
    int dueCount();
}
