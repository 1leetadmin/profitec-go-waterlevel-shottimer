#include "storage.h"
#include "settings.h"
#include "config.h"
#include <LittleFS.h>
#include <SD.h>
#include <SPI.h>
#include <Preferences.h>
#include <time.h>

namespace {
    bool fsOk = false;
    bool sdOk = false;
    SPIClass sdSpi(VSPI);
    uint16_t nextId = 1;
    const int KEEP = 24;            // recordings kept in the internal flash
    const size_t KEEP_FREE = 12 * 1024;

    struct RunHeader {
        uint32_t magic;             // 'E61R'
        uint16_t n;
        uint16_t id;
        ShotRecord r;
    };
    const uint32_t MAGIC = 0x52313645;

    String runPath(uint16_t id) { return "/r/" + String(id) + ".bin"; }

    void saveNextId() {
        Preferences p;
        p.begin("e61s", false);
        p.putUShort("next", nextId);
        p.end();
    }

    void prune(size_t keepFree = KEEP_FREE) {
        if(!fsOk) return;
        // oldest first: numbers below nextId - KEEP, then by space
        for(int tries = 0; tries < 64; tries++) {
            File dir = LittleFS.open("/r");
            if(!dir) return;
            uint16_t oldest = 0;
            int count = 0;
            for(File f = dir.openNextFile(); f; f = dir.openNextFile()) {
                uint16_t id = (uint16_t)atoi(f.name());
                f.close();
                if(!id) continue;
                count++;
                // ids wrap at 65535: treat "distance behind nextId" as age
                if(!oldest || (uint16_t)(nextId - id) > (uint16_t)(nextId - oldest)) oldest = id;
            }
            dir.close();
            bool full = LittleFS.totalBytes() - LittleFS.usedBytes() < keepFree;
            if(!oldest || (count <= KEEP && !full)) return;
            LittleFS.remove(runPath(oldest));
        }
    }

    String timeStr(uint32_t epoch, const char* fmt) {
        if(!epoch) return "";
        time_t t = epoch;
        struct tm tmv;
        localtime_r(&t, &tmv);
        char b[32];
        strftime(b, sizeof(b), fmt, &tmv);
        return b;
    }

    String csvField(const char* s) {
        String o = "\"";
        for(; *s; s++) o += *s == '"' ? String("\"\"") : String(*s);
        if(o.length() > 1 && strchr("=+-@", o[1])) o = "\"'" + o.substring(1);
        return o + "\"";
    }
}

namespace Storage {

void begin() {
    fsOk = LittleFS.begin(true, "/littlefs", 5, "spiffs");
    if(fsOk && !LittleFS.exists("/r")) LittleFS.mkdir("/r");
    Preferences p;
    p.begin("e61s", true);
    nextId = p.getUShort("next", 1);
    p.end();
    if(!nextId) nextId = 1;
    Serial.printf("Storage: flash %s, %s\r\n", fsOk ? "OK" : "FAILED", flashInfo().c_str());

    sdSpi.begin(PIN_SD_SCK, PIN_SD_MISO, PIN_SD_MOSI, PIN_SD_CS);
    sdRetry();
    Serial.printf("Storage: microSD %s\r\n", sdInfo().c_str());
}

uint16_t saveRun(const ShotRecord& r, const uint16_t* lvl, const uint8_t* rat, int n) {
    if(n < 20) return 0;            // under 2 s: nothing worth keeping
    uint16_t id = nextId++;
    if(!nextId) nextId = 1;
    saveNextId();
    RunHeader h = {MAGIC, (uint16_t)n, id, r};
    h.r.traceId = id;
    bool any = false;
    if(fsOk) {
        prune();
        File f = LittleFS.open(runPath(id), "w");
        if(f) {
            f.write((const uint8_t*)&h, sizeof(h));
            f.write((const uint8_t*)lvl, n * sizeof(uint16_t));
            f.write(rat, n);
            f.close();
            any = true;
        }
    }
    if(sdOk && Store::s.sdLog) {
        // readable copy on the card: one CSV per run
        String path = "/e61/runs/" + String(id) + ".csv";
        File f = SD.open(path, FILE_WRITE);
        if(f) {
            f.print("seconds,vibration,pump_share\r\n");
            char line[32];
            for(int i = 0; i < n; i++) {
                snprintf(line, sizeof(line), "%.1f,%.2f,%.2f\r\n", i / 10.0f, lvl[i] / 100.0f, rat[i] / 255.0f);
                f.print(line);
            }
            f.close();
            any = true;
        } else {
            sdOk = false;           // card pulled out
        }
    }
    return any ? id : 0;
}

void logShot(const ShotRecord& r) {
    if(!sdOk || !Store::s.sdLog) return;
    const char* path = "/e61/shots.csv";
    bool fresh = !SD.exists(path);
    File f = SD.open(path, FILE_APPEND);
    if(!f) { sdOk = false; return; }
    if(fresh) f.print("date,time,machine,seconds,type,score,steadiness,recipe,target,dose_g,yield_g,"
                      "ratio,first_drip_s,taste,bean,days_off_roast,grind,avg_vibration,manual,recording\r\n");
    static const char* TASTE[] = {"", "sour", "balanced", "bitter"};
    String c = timeStr(r.epoch, "%Y-%m-%d") + "," + timeStr(r.epoch, "%H:%M:%S") + ",";
    c += csvField(Store::machineName()) + ",";
    c += String(r.durationDs / 10.0f, 1) + ",";
    c += r.flush ? (r.flags & REC_REFILL ? "refill," : "flush,") : "shot,";
    c += r.flush ? String("") : String(r.score); c += ",";
    c += r.flush ? String("") : String(r.steadiness); c += ",";
    c += csvField(r.preset < NUM_PRESETS ? Store::s.presets[r.preset].name : "") + ",";
    c += String(r.targetS) + ",";
    c += String(r.doseDg / 10.0f, 1) + ",";
    c += r.yieldDg ? String(r.yieldDg / 10.0f, 1) : String(""); c += ",";
    c += r.yieldDg && r.doseDg ? String((float)r.yieldDg / r.doseDg, 2) : String(""); c += ",";
    c += r.dripDs ? String(r.dripDs / 10.0f, 1) : String(""); c += ",";
    c += TASTE[r.taste & 3]; c += ",";
    c += csvField(r.bean) + ",";
    c += r.roastDays >= 0 ? String(r.roastDays) : String(""); c += ",";
    c += csvField(r.grind) + ",";
    c += String(r.avgVibCenti / 100.0f, 2) + ",";
    c += (r.flags & REC_MANUAL) ? "yes," : "no,";
    c += r.traceId ? String(r.traceId) : String("");
    c += "\r\n";
    f.print(c);
    f.close();
}

bool readRun(uint16_t id, uint16_t* lvl, uint8_t* rat, int& n, int max) {
    n = 0;
    if(!fsOk || !id) return false;
    File f = LittleFS.open(runPath(id), "r");
    if(!f) return false;
    RunHeader h;
    if(f.read((uint8_t*)&h, sizeof(h)) != sizeof(h) || h.magic != MAGIC) { f.close(); return false; }
    int cnt = min((int)h.n, max);
    f.read((uint8_t*)lvl, cnt * sizeof(uint16_t));
    if(h.n > cnt) f.seek(sizeof(h) + h.n * sizeof(uint16_t));
    f.read(rat, cnt);
    f.close();
    n = cnt;
    return true;
}

bool sdPresent() { return sdOk; }

bool sdRetry() {
    SD.end();
    sdOk = SD.begin(PIN_SD_CS, sdSpi, 10000000, "/sd", 3);
    if(sdOk && SD.cardType() == CARD_NONE) { SD.end(); sdOk = false; }
    if(sdOk) {
        if(!SD.exists("/e61")) SD.mkdir("/e61");
        if(!SD.exists("/e61/runs")) SD.mkdir("/e61/runs");
    }
    return sdOk;
}

fs::FS* disk() { return sdOk ? (fs::FS*)&SD : fsOk ? (fs::FS*)&LittleFS : nullptr; }

bool makeRoom(size_t bytes) {
    if(!fsOk) return false;
    prune(bytes + KEEP_FREE);
    return LittleFS.totalBytes() - LittleFS.usedBytes() >= bytes + 8 * 1024;
}

String sdInfo() {
    if(!sdOk) return "no card";
    char b[48];
    snprintf(b, sizeof(b), "%.1f GB card, %.1f MB used", SD.cardSize() / 1e9, SD.usedBytes() / 1e6);
    return b;
}

String flashInfo() {
    if(!fsOk) return "flash storage failed";
    int count = 0;
    File dir = LittleFS.open("/r");
    if(dir) {
        for(File f = dir.openNextFile(); f; f = dir.openNextFile()) { count++; f.close(); }
        dir.close();
    }
    char b[48];
    snprintf(b, sizeof(b), "%d recordings, %u of %u KB", count,
             (unsigned)(LittleFS.usedBytes() / 1024), (unsigned)(LittleFS.totalBytes() / 1024));
    return b;
}

bool sdOpen(const char* path, fs::File& out) {
    if(!sdOk) return false;
    out = SD.open(path, FILE_READ);
    return (bool)out;
}

void clearRuns() {
    if(!fsOk) return;
    File dir = LittleFS.open("/r");
    if(!dir) return;
    String names[64];
    int k = 0;
    for(File f = dir.openNextFile(); f && k < 64; f = dir.openNextFile()) { names[k++] = f.name(); f.close(); }
    dir.close();
    for(int i = 0; i < k; i++) LittleFS.remove("/r/" + names[i]);
}

}
