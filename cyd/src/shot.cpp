#include "shot.h"
#include "settings.h"
#include <Preferences.h>
#include "storage.h"
#include <time.h>

namespace {
    using namespace Shot;

    State st = IDLE;
    uint32_t firstVibMs = 0;
    uint32_t lastVibMs = 0;
    uint32_t resultUntil = 0;
    float finalS = 0;
    bool finalFlush = false;
    bool pumpNow = false;
    uint32_t lastShotEnd = 0;
    uint32_t lastWindowMs = 0;
    bool sensorLost = false;
    const char* kind = "Shot";
    int sessionShots = 0;

    uint8_t traceBuf[TRACE_LEN];
    int traceN = 0;
    // full recording of the run: 10 windows per second, up to SHOT_MAX_S
    const int REC_MAX = SHOT_MAX_S * 10;
    uint16_t recLvl[REC_MAX];
    uint8_t recRat[REC_MAX];
    int recN = 0;
    bool manualRun = false;
    uint32_t dripMs = 0;
    bool lostThisRun = false;
    uint8_t driftCount = 0;
    bool drift = false;
    bool endedFlag = false;

    // steadiness stats over the running part of the shot
    double sumL = 0, sumL2 = 0, sumAll = 0;
    int nL = 0, nAll = 0;

    // history ring buffer
    Preferences hp;
    ShotRecord hist[HISTORY_LEN];
    int histHead = 0;   // index of the next write
    int histCount = 0;

    bool clockValid() {
        return time(nullptr) > 1700000000;   // after Nov 2023 = NTP has run
    }

    void saveHistory() {
        hp.putBytes("h2", hist, sizeof(hist));
        hp.putInt("head", histHead);
        hp.putInt("count", histCount);
    }

    // cyd-r3/r4 history records (version 1), converted on first start
    struct ShotRecordV1 {
        uint32_t epoch, uptimeS;
        uint16_t durationDs;
        uint8_t flush, score, preset, steadiness;
        uint16_t avgVibCenti;
        char bean[24];
        char grind[8];
    };

    void loadHistory() {
        hp.begin("e61h", false);
        memset(hist, 0, sizeof(hist));
        if(hp.getBytesLength("h2") == sizeof(hist)) {
            hp.getBytes("h2", hist, sizeof(hist));
        } else if(hp.getBytesLength("h") == sizeof(ShotRecordV1) * HISTORY_LEN) {
            ShotRecordV1* old = (ShotRecordV1*)malloc(sizeof(ShotRecordV1) * HISTORY_LEN);
            if(old) {
                hp.getBytes("h", old, sizeof(ShotRecordV1) * HISTORY_LEN);
                for(int i = 0; i < HISTORY_LEN; i++) {
                    ShotRecord& r = hist[i];
                    const ShotRecordV1& o = old[i];
                    r.epoch = o.epoch; r.uptimeS = o.uptimeS; r.durationDs = o.durationDs;
                    r.flush = o.flush; r.score = o.score; r.preset = o.preset;
                    r.steadiness = o.steadiness; r.avgVibCenti = o.avgVibCenti;
                    memcpy(r.bean, o.bean, sizeof(r.bean));
                    memcpy(r.grind, o.grind, sizeof(r.grind));
                    r.roastDays = -1;
                    r.targetS = r.preset < NUM_PRESETS ? Store::s.presets[r.preset].targetS : 0;
                }
                free(old);
                histHead = hp.getInt("head", 0) % HISTORY_LEN;
                histCount = constrain(hp.getInt("count", 0), 0, HISTORY_LEN);
                saveHistory();
                hp.remove("h");
                return;
            }
        } else {
            return;
        }
        histHead = hp.getInt("head", 0) % HISTORY_LEN;
        histCount = constrain(hp.getInt("count", 0), 0, HISTORY_LEN);
    }

    // Start threshold while waiting, a lower stop threshold once a run has
    // begun (hysteresis), so the timer doesn't flicker at the edge.
    bool isPump(const VibWindow& w) {
        float th = Store::s.vibThresh;
        if(st == RUNNING || st == ARMING) th *= Store::s.stopPct / 100.0f;
        if(w.level <= th) return false;
        if(Store::s.pumpFilter && w.pumpRatio < Store::s.pumpRatioMin) return false;
        return true;
    }

    void traceAdd(float level, float ratio = 0) {
        if(recN < REC_MAX) {
            recLvl[recN] = (uint16_t)constrain(level * 100.0f, 0.0f, 65535.0f);
            recRat[recN] = (uint8_t)constrain(ratio * 255.0f, 0.0f, 255.0f);
            recN++;
        }
        if(traceN >= TRACE_LEN) return;
        float v = level / (Store::s.vibThresh * 4.0f) * 255.0f;
        traceBuf[traceN++] = (uint8_t)constrain(v, 0.0f, 255.0f);
    }

    uint8_t computeScore(float t, uint8_t& steadyOut) {
        const Preset& p = Store::preset();
        float timeScore = 100.0f - fabsf(t - p.targetS) * 10.0f;
        timeScore = constrain(timeScore, 0.0f, 100.0f);
        float steady = 50;   // unknown -> neutral
        if(nL >= 10) {
            double mean = sumL / nL;
            double var = sumL2 / nL - mean * mean;
            if(var < 0) var = 0;
            double cv = mean > 1e-6 ? sqrt(var) / mean : 1.0;
            steady = constrain((float)(100.0 * (1.0 - cv)), 0.0f, 100.0f);
        }
        steadyOut = (uint8_t)steady;
        return (uint8_t)lroundf(0.7f * timeScore + 0.3f * steady);
    }

    // learned shot / refill vibration levels (exponential average)
    void learn(bool refill, float lvl) {
        if(!(lvl > 0)) return;
        float& m = refill ? Store::s.refillLvl : Store::s.shotLvl;
        uint16_t& n = refill ? Store::s.refillLvlN : Store::s.shotLvlN;
        m = n == 0 ? lvl : m + (lvl - m) * (n < 5 ? 1.0f / (n + 1) : 0.2f);
        if(n < 60000) n++;
        Store::save();
    }

    // Decide what a finished pump run was. Duration first; for longer runs
    // also the learned vibration of refills vs shots (only once you have
    // corrected at least two refills and there are three shots to compare).
    bool classifyFlush(float t, float avgLvl) {
        kind = "Shot";
        if(t < Store::s.flushUnderS) { kind = "Flush"; return true; }
        if(Store::s.maxShotS && t > Store::s.maxShotS) { kind = "Refill (long run)"; return true; }
        if(Store::s.learnRefill && Store::s.refillLvlN >= 2 && Store::s.shotLvlN >= 3 && avgLvl > 0) {
            float dS = fabsf(logf(avgLvl / Store::s.shotLvl));
            float dR = fabsf(logf(avgLvl / Store::s.refillLvl));
            if(dR < dS * 0.7f) { kind = "Refill (learned)"; return true; }
        }
        return false;
    }

    void finish() {
        float t = (lastVibMs - firstVibMs) / 1000.0f;
        if(t > SHOT_MAX_S) t = SHOT_MAX_S;
        finalS = t;
        float avgLvl = nAll ? sumAll / nAll : 0;
        if(manualRun) { kind = "Shot"; finalFlush = false; }   // you started it: it's a shot
        else finalFlush = classifyFlush(t, avgLvl);
        if(!finalFlush && !manualRun && Store::s.learnRefill) learn(false, avgLvl);
        // drift: compare with the usual vibration of your shots
        if(!finalFlush && !manualRun && avgLvl > 0) {
            float& b = Store::s.baseline;
            uint16_t& bn = Store::s.baselineN;
            if(bn >= 5 && fabsf(avgLvl - b) / b > 0.35f) { if(driftCount < 255) driftCount++; }
            else driftCount = 0;
            drift = Store::s.driftWarn && driftCount >= 3;
            b = bn == 0 ? avgLvl : b + (avgLvl - b) * (bn < 10 ? 1.0f / (bn + 1) : 0.1f);
            if(bn < 60000) bn++;
        }

        ShotRecord r;
        memset(&r, 0, sizeof(r));
        r.epoch = clockValid() ? (uint32_t)time(nullptr) : 0;
        r.uptimeS = millis() / 1000;
        r.durationDs = (uint16_t)lroundf(t * 10);
        r.flush = finalFlush;
        r.preset = Store::s.preset;
        r.avgVibCenti = nAll ? (uint16_t)constrain(sumAll / nAll * 100.0, 0.0, 65535.0) : 0;
        r.dripDs = dripMs > firstVibMs ? (uint16_t)((dripMs - firstVibMs) / 100) : 0;
        r.doseDg = Store::preset().doseDg;
        r.targetS = Store::preset().targetS;
        r.roastDays = (int16_t)Store::daysOffRoast();
        r.profile = Store::s.profile;
        r.flags = (manualRun ? REC_MANUAL : 0) | (lostThisRun ? REC_SENSOR_LOST : 0) |
                  (finalFlush && strncmp(kind, "Refill", 6) == 0 ? REC_REFILL : 0);
        r.traceId = Storage::saveRun(r, recLvl, recRat, recN);
        if(finalFlush) {
            r.score = 255;
            Store::c.lifetimeFlushes++;
        } else {
            r.score = computeScore(t, r.steadiness);
            const Bag* bg = Store::bag();
            strlcpy(r.bean, bg ? bg->name : Store::s.bean, sizeof(r.bean));
            if(bg) { Store::s.bags[Store::s.activeBag].usedDg += r.doseDg; Store::save(); }
            strlcpy(r.grind, Store::s.grind, sizeof(r.grind));
            Store::c.lifetimeShots++;
            Store::c.shotsSinceBackflush++;
            Store::c.shotsSinceDescale++;
            Store::c.shotsSinceGasket++;
            sessionShots++;
            lastShotEnd = millis();
        }
        Store::saveCounters();
        hist[histHead] = r;
        histHead = (histHead + 1) % HISTORY_LEN;
        if(histCount < HISTORY_LEN) histCount++;
        saveHistory();

        st = RESULT;
        // shots stay until the next shot or a tap (or the set time);
        // flushes and refills only briefly
        if(finalFlush) resultUntil = millis() + 5000;
        else resultUntil = Store::s.resultHoldS ? millis() + Store::s.resultHoldS * 1000UL : 0;
        manualRun = false;
        endedFlag = true;
        Storage::logShot(r);
    }

    bool wasResult = false;

    void startArming(const VibWindow& w) {
        wasResult = st == RESULT;
        firstVibMs = w.ms - 1000 / (IMU_SAMPLE_HZ / IMU_WINDOW);  // window start
        lastVibMs = w.ms;
        traceN = 0;
        recN = 0;
        dripMs = 0;
        lostThisRun = false;
        sumL = sumL2 = sumAll = 0;
        nL = nAll = 0;
        st = ARMING;
    }

    int dayOf(uint32_t epoch) {
        time_t t = epoch;
        struct tm tmv;
        localtime_r(&t, &tmv);
        return tmv.tm_year * 400 + tmv.tm_yday;
    }

    const char* SERVICE_NAMES[NUM_SERVICE] = {"Backflush", "Descale", "Gasket"};

    uint32_t* serviceEpoch(int i) {
        switch(i) {
            case DESCALE: return &Store::c.descaleEpoch;
            case GASKET: return &Store::c.gasketEpoch;
            default: return &Store::c.backflushEpoch;
        }
    }

    int daysSince(uint32_t epoch) {
        if(!clockValid() || epoch == 0) return -1;
        return (int)((time(nullptr) - (time_t)epoch) / 86400);
    }
}

namespace Shot {

void begin() {
    loadHistory();
}

bool update(const VibWindow& w) {
    lastWindowMs = millis();
    bool pump = isPump(w);
    pumpNow = pump;
    bool ended = false;
    switch(st) {
        case IDLE:
        case RESULT:
            if(pump) startArming(w);
            break;
        case ARMING:
            traceAdd(w.level, w.pumpRatio);
            sumAll += w.level; nAll++;
            if(pump) {
                lastVibMs = w.ms;
                if(w.ms - firstVibMs >= Store::s.startDebounceMs) st = RUNNING;
            } else if(w.ms - lastVibMs > Store::s.stopDelayMs) {
                // just a bump: forget it, keep showing the last result
                bool hold = wasResult && (resultUntil == 0 || (int32_t)(millis() - resultUntil) < 0);
                st = hold ? RESULT : IDLE;
            }
            break;
        case RUNNING:
            traceAdd(w.level, w.pumpRatio);
            sumAll += w.level; nAll++;
            if(w.ms - firstVibMs > 3000) {   // skip the ramp-up for steadiness
                sumL += w.level; sumL2 += (double)w.level * w.level; nL++;
            }
            if(manualRun) {
                // you started it: it runs until you tap Stop (or the limit)
                if(millis() - firstVibMs > (uint32_t)SHOT_MAX_S * 1000) {
                    lastVibMs = millis();
                    finish();
                    ended = true;
                }
            } else if(pump) {
                lastVibMs = w.ms;
                if(w.ms - firstVibMs > (uint32_t)SHOT_MAX_S * 1000) {
                    finish();   // stuck on (sensor problem?): close it
                    ended = true;
                }
            } else if(w.ms - lastVibMs > Store::s.stopDelayMs) {
                finish();
                ended = true;
            }
            break;
    }
    if(pump && !manualRun) lastVibMs = max(lastVibMs, w.ms);
    return ended;
}

void tick() {
    if(st == RESULT && resultUntil && (int32_t)(millis() - resultUntil) > 0) st = IDLE;
    // Sensor stopped sending in the middle of a run: close it (a shot) or
    // forget it (still arming), instead of counting forever. A run you
    // started by hand keeps going.
    if((st == RUNNING || st == ARMING) && !manualRun && millis() - lastWindowMs > 1500) {
        if(st == RUNNING) { lostThisRun = true; finish(); sensorLost = true; }
        else st = IDLE;
    }
    if(manualRun && st == RUNNING && millis() - firstVibMs > (uint32_t)SHOT_MAX_S * 1000) {
        lastVibMs = millis();
        finish();
    }
    // Start the day-based reminders once the clock is known
    static uint32_t lastCheck = 0;
    if(millis() - lastCheck > 5000 && clockValid()) {
        lastCheck = millis();
        bool changed = false;
        for(int i = 0; i < NUM_SERVICE; i++) {
            uint32_t* e = serviceEpoch(i);
            if(*e == 0) { *e = (uint32_t)time(nullptr); changed = true; }
        }
        if(changed) Store::saveCounters();
    }
}

State state() { return st; }

float elapsedS() {
    if(st == RESULT) return finalS;
    if(st == RUNNING || st == ARMING) return (millis() - firstVibMs) / 1000.0f;
    return 0;
}

bool lastWasFlush() { return finalFlush; }
const char* lastKind() { return kind; }
bool takeEnded() { bool b = endedFlag; endedFlag = false; return b; }

void manualStart() {
    if(st == RUNNING || st == ARMING) return;
    uint32_t now = millis();
    VibWindow w = {};
    w.ms = now;
    startArming(w);
    firstVibMs = now;
    lastVibMs = now;
    manualRun = true;
    st = RUNNING;
}

void manualStop() {
    if(st != RUNNING && st != ARMING) return;
    if(st == ARMING && !manualRun) { st = IDLE; return; }   // not a shot yet
    lastVibMs = millis();
    finish();
}

bool manual() { return manualRun; }

void markDrip() {
    if((st == RUNNING || st == ARMING) && !dripMs) dripMs = millis();
}

float dripS() { return dripMs > firstVibMs ? (dripMs - firstVibMs) / 1000.0f : 0; }
bool driftWarning() { return drift; }
void clearDrift() { drift = false; driftCount = 0; Store::s.baseline = 0; Store::s.baselineN = 0; }

const char* grindHint(const ShotRecord& r) {
    if(r.flush) return "";
    float t = r.durationDs / 10.0f;
    float target = r.targetS ? r.targetS : Store::preset().targetS;
    float w = max(1, (int)Store::s.zoneWindowS);
    bool fast = t < target - w, slow = t > target + w;
    if(r.taste == 1 && slow) return "Sour but slow: check dose / puck prep";
    if(r.taste == 3 && fast) return "Bitter but fast: check for channeling";
    if(r.taste == 1 || fast) return "Grind finer";
    if(r.taste == 3 || slow) return "Grind coarser";
    if(r.taste == 2) return "Keep this grind";
    return "On time: keep this grind";
}

int recLen() { return recN; }
const uint16_t* recLevel() { return recLvl; }
const uint8_t* recRatio() { return recRat; }

bool record(int i, ShotRecord*& out) {
    if(i < 0 || i >= histCount) return false;
    out = &hist[(histHead + HISTORY_LEN - 1 - i) % HISTORY_LEN];
    return true;
}

void setTaste(int i, uint8_t taste) {
    ShotRecord* r;
    if(!record(i, r)) return;
    r->taste = taste > 3 ? 0 : taste;
    saveHistory();
}

void setYield(int i, uint16_t yieldDg) {
    ShotRecord* r;
    if(!record(i, r)) return;
    r->yieldDg = yieldDg;
    saveHistory();
}
bool takeSensorLost() { bool b = sensorLost; sensorLost = false; return b; }

void setFlush(int i, bool flush) {
    if(i < 0 || i >= histCount) return;
    ShotRecord& r = hist[(histHead + HISTORY_LEN - 1 - i) % HISTORY_LEN];
    if((bool)r.flush == flush) return;
    r.flush = flush;
    Counters& c = Store::c;
    if(flush) {
        if(c.lifetimeShots) c.lifetimeShots--;
        if(c.shotsSinceBackflush) c.shotsSinceBackflush--;
        if(c.shotsSinceDescale) c.shotsSinceDescale--;
        if(c.shotsSinceGasket) c.shotsSinceGasket--;
        if(sessionShots) sessionShots--;
        c.lifetimeFlushes++;
        r.score = 255;
        // a long run you call a flush teaches the refill level
        if(r.durationDs >= Store::s.flushUnderS * 10 && Store::s.learnRefill) learn(true, r.avgVibCenti / 100.0f);
    } else {
        if(c.lifetimeFlushes) c.lifetimeFlushes--;
        c.lifetimeShots++;
        c.shotsSinceBackflush++;
        c.shotsSinceDescale++;
        c.shotsSinceGasket++;
        sessionShots++;
        uint8_t steady = r.steadiness;
        float t = r.durationDs / 10.0f;
        float timeScore = constrain(100.0f - fabsf(t - Store::preset().targetS) * 10.0f, 0.0f, 100.0f);
        r.score = (uint8_t)lroundf(0.7f * timeScore + 0.3f * steady);
        if(Store::s.learnRefill) learn(false, r.avgVibCenti / 100.0f);
    }
    if(i == 0 && st == RESULT) { finalFlush = flush; kind = flush ? "Flush" : "Shot"; }
    Store::saveCounters();
    saveHistory();
}

namespace {
    ShotRecord undoRec;
    int undoIdx = -1;
    void countRecord(const ShotRecord& r, int d) {
        Counters& c = Store::c;
        auto add = [d](uint32_t& v) { if(d > 0) v++; else if(v) v--; };
        if(r.flush) { add(c.lifetimeFlushes); return; }
        add(c.lifetimeShots); add(c.shotsSinceBackflush); add(c.shotsSinceDescale); add(c.shotsSinceGasket);
        if(d > 0) sessionShots++; else if(sessionShots) sessionShots--;
    }
}

bool canUndo() { return undoIdx >= 0; }

bool undoRemove() {
    if(undoIdx < 0) return false;
    ShotRecord all[HISTORY_LEN];
    int n = 0;
    int ins = constrain(undoIdx, 0, histCount);      // newest-first position
    for(int k = histCount - 1; k >= -1; k--) {         // oldest first
        if(k == ins - 1 && n < HISTORY_LEN) all[n++] = undoRec;
        if(k < 0) break;
        ShotRecord r;
        history(k, r);
        if(n < HISTORY_LEN) all[n++] = r;
    }
    memset(hist, 0, sizeof(hist));
    for(int k = 0; k < n; k++) hist[k] = all[k];
    histCount = n;
    histHead = n % HISTORY_LEN;
    countRecord(undoRec, 1);
    undoIdx = -1;
    Store::saveCounters();
    saveHistory();
    return true;
}

void remove(int i) {
    if(i < 0 || i >= histCount) return;
    history(i, undoRec);
    undoIdx = i;
    ShotRecord all[HISTORY_LEN];
    int n = 0;
    for(int k = histCount - 1; k >= 0; k--) {          // oldest first
        ShotRecord r;
        history(k, r);
        if(k == i) {
            countRecord(r, -1);
            continue;
        }
        all[n++] = r;
    }
    memset(hist, 0, sizeof(hist));
    for(int k = 0; k < n; k++) hist[k] = all[k];
    histCount = n;
    histHead = n % HISTORY_LEN;
    if(i == 0 && st == RESULT) st = IDLE;
    Store::saveCounters();
    saveHistory();
}

const ShotRecord* last() {
    if(histCount == 0) return nullptr;
    return &hist[(histHead + HISTORY_LEN - 1) % HISTORY_LEN];
}

void dismissResult() { if(st == RESULT) st = IDLE; }
bool pumpActive() { return pumpNow; }
uint32_t lastPumpMs() { return lastVibMs; }
uint32_t lastShotEndMs() { return lastShotEnd; }

const uint8_t* trace() { return traceBuf; }
int traceLen() { return traceN; }

int historyCount() { return histCount; }

bool history(int i, ShotRecord& out) {
    if(i < 0 || i >= histCount) return false;
    out = hist[(histHead + HISTORY_LEN - 1 - i) % HISTORY_LEN];
    return true;
}

void clearHistory() {
    histHead = 0;
    histCount = 0;
    memset(hist, 0, sizeof(hist));
    saveHistory();
}

void historyRaw(const uint8_t*& data, size_t& len, int& head, int& count) {
    data = (const uint8_t*)hist;
    len = sizeof(hist);
    head = histHead;
    count = histCount;
}

bool restoreHistory(const uint8_t* data, size_t len, int head, int count) {
    if(len != sizeof(hist)) return false;      // other record layout: skip
    memcpy(hist, data, len);
    histHead = constrain(head, 0, HISTORY_LEN - 1);
    histCount = constrain(count, 0, HISTORY_LEN);
    saveHistory();
    return true;
}

ShotStats stats() {
    ShotStats s = {0, 0, 0, 0, 0};
    bool clk = clockValid();
    int today = clk ? dayOf(time(nullptr)) : 0;
    float times[10];
    int nt = 0;
    float scoreSum = 0;
    for(int i = 0; i < histCount; i++) {
        ShotRecord r;
        history(i, r);
        if(r.flush) continue;
        s.count++;
        if(clk && r.epoch && dayOf(r.epoch) == today) s.today++;
        if(nt < 10) {
            times[nt++] = r.durationDs / 10.0f;
            scoreSum += r.score;
        }
    }
    if(!clk) s.today = sessionShots;
    if(nt) {
        float sum = 0;
        for(int i = 0; i < nt; i++) sum += times[i];
        s.avgS = sum / nt;
        float var = 0;
        for(int i = 0; i < nt; i++) var += (times[i] - s.avgS) * (times[i] - s.avgS);
        s.sdS = sqrtf(var / nt);
        s.avgScore = scoreSum / nt;
    }
    return s;
}

const char* serviceName(int i) { return SERVICE_NAMES[constrain(i, 0, NUM_SERVICE - 1)]; }

bool serviceDue(int i) {
    switch(i) {
        case BACKFLUSH:
            return Store::s.backflushEvery > 0 &&
                   Store::c.shotsSinceBackflush >= Store::s.backflushEvery;
        case DESCALE: {
            int d = daysSince(Store::c.descaleEpoch);
            return Store::s.descaleDays > 0 && d >= 0 && d >= Store::s.descaleDays;
        }
        case GASKET: {
            int d = daysSince(Store::c.gasketEpoch);
            return Store::s.gasketDays > 0 && d >= 0 && d >= Store::s.gasketDays;
        }
    }
    return false;
}

String serviceStatus(int i) {
    char b[40];
    switch(i) {
        case BACKFLUSH:
            if(Store::s.backflushEvery == 0) return "off";
            snprintf(b, sizeof(b), "%lu/%u shots",
                (unsigned long)Store::c.shotsSinceBackflush, Store::s.backflushEvery);
            return b;
        case DESCALE:
        case GASKET: {
            uint16_t limit = i == DESCALE ? Store::s.descaleDays : Store::s.gasketDays;
            uint32_t shots = i == DESCALE ? Store::c.shotsSinceDescale : Store::c.shotsSinceGasket;
            if(limit == 0) return "off";
            int d = daysSince(*serviceEpoch(i));
            if(d < 0) {
                snprintf(b, sizeof(b), "%lu shots, no clock", (unsigned long)shots);
            } else {
                int left = (int)limit - d;
                if(left > 0) snprintf(b, sizeof(b), "%d days left", left);
                else snprintf(b, sizeof(b), "due (%d d)", d);
            }
            return b;
        }
    }
    return "";
}

void serviceDone(int i) {
    uint32_t now = clockValid() ? (uint32_t)time(nullptr) : 0;
    switch(i) {
        case BACKFLUSH:
            Store::c.shotsSinceBackflush = 0;
            Store::c.backflushEpoch = now;
            break;
        case DESCALE:
            Store::c.shotsSinceDescale = 0;
            Store::c.descaleEpoch = now;
            break;
        case GASKET:
            Store::c.shotsSinceGasket = 0;
            Store::c.gasketEpoch = now;
            break;
    }
    Store::saveCounters();
}

int dueCount() {
    int n = 0;
    for(int i = 0; i < NUM_SERVICE; i++) if(serviceDue(i)) n++;
    return n;
}

}
