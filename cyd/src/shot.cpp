#include "shot.h"
#include "settings.h"
#include <Preferences.h>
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
        hp.putBytes("h", hist, sizeof(hist));
        hp.putInt("head", histHead);
        hp.putInt("count", histCount);
    }

    void loadHistory() {
        hp.begin("e61h", false);
        if(hp.getBytesLength("h") == sizeof(hist)) {
            hp.getBytes("h", hist, sizeof(hist));
            histHead = hp.getInt("head", 0) % HISTORY_LEN;
            histCount = constrain(hp.getInt("count", 0), 0, HISTORY_LEN);
        } else {
            memset(hist, 0, sizeof(hist));
        }
    }

    bool isPump(const VibWindow& w) {
        if(w.level <= Store::s.vibThresh) return false;
        if(Store::s.pumpFilter && w.pumpRatio < Store::s.pumpRatioMin) return false;
        return true;
    }

    void traceAdd(float level) {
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
        finalFlush = classifyFlush(t, avgLvl);
        if(!finalFlush && Store::s.learnRefill) learn(false, avgLvl);

        ShotRecord r;
        memset(&r, 0, sizeof(r));
        r.epoch = clockValid() ? (uint32_t)time(nullptr) : 0;
        r.uptimeS = millis() / 1000;
        r.durationDs = (uint16_t)lroundf(t * 10);
        r.flush = finalFlush;
        r.preset = Store::s.preset;
        r.avgVibCenti = nAll ? (uint16_t)constrain(sumAll / nAll * 100.0, 0.0, 65535.0) : 0;
        if(finalFlush) {
            r.score = 255;
            Store::c.lifetimeFlushes++;
        } else {
            r.score = computeScore(t, r.steadiness);
            strlcpy(r.bean, Store::s.bean, sizeof(r.bean));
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
        resultUntil = millis() + SHOT_RESULT_HOLD_MS;
    }

    void startArming(const VibWindow& w) {
        firstVibMs = w.ms - 1000 / (IMU_SAMPLE_HZ / IMU_WINDOW);  // window start
        lastVibMs = w.ms;
        traceN = 0;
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
            traceAdd(w.level);
            sumAll += w.level; nAll++;
            if(pump) {
                lastVibMs = w.ms;
                if(w.ms - firstVibMs >= Store::s.startDebounceMs) st = RUNNING;
            } else if(w.ms - lastVibMs > Store::s.stopDelayMs) {
                // just a bump: forget it, keep showing the last result
                st = (int32_t)(millis() - resultUntil) < 0 ? RESULT : IDLE;
            }
            break;
        case RUNNING:
            traceAdd(w.level);
            sumAll += w.level; nAll++;
            if(w.ms - firstVibMs > 3000) {   // skip the ramp-up for steadiness
                sumL += w.level; sumL2 += (double)w.level * w.level; nL++;
            }
            if(pump) {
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
    if(pump) lastVibMs = max(lastVibMs, w.ms);
    return ended;
}

void tick() {
    if(st == RESULT && (int32_t)(millis() - resultUntil) > 0) st = IDLE;
    // Sensor stopped sending in the middle of a run: close it (a shot) or
    // forget it (still arming), instead of counting forever.
    if((st == RUNNING || st == ARMING) && millis() - lastWindowMs > 1500) {
        if(st == RUNNING) { finish(); sensorLost = true; }
        else st = IDLE;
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

void remove(int i) {
    if(i < 0 || i >= histCount) return;
    ShotRecord all[HISTORY_LEN];
    int n = 0;
    for(int k = histCount - 1; k >= 0; k--) {          // oldest first
        ShotRecord r;
        history(k, r);
        if(k == i) {
            Counters& c = Store::c;
            if(r.flush) { if(c.lifetimeFlushes) c.lifetimeFlushes--; }
            else {
                if(c.lifetimeShots) c.lifetimeShots--;
                if(c.shotsSinceBackflush) c.shotsSinceBackflush--;
                if(c.shotsSinceDescale) c.shotsSinceDescale--;
                if(c.shotsSinceGasket) c.shotsSinceGasket--;
                if(sessionShots) sessionShots--;
            }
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
