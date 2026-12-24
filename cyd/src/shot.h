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
};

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
    void setFlush(int i, bool flush);   // correct a record (and learn from it)
    void remove(int i);                 // delete a record
    ShotStats stats();

    // service reminders
    enum Service { BACKFLUSH, DESCALE, GASKET, NUM_SERVICE };
    const char* serviceName(int i);
    bool serviceDue(int i);
    String serviceStatus(int i);  // e.g. "12 / 50 shots" or "34 days left"
    void serviceDone(int i);
    int dueCount();
}
