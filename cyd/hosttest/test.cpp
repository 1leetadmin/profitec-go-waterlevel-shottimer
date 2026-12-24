// Runs the real shot, settings and update-check code with made-up input.
#include <Arduino.h>
#include <Preferences.h>
#include <esp_system.h>
#include <stddef.h>
#include <fstream>
#include <iterator>
#include "../src/config.h"
#include "../src/settings.h"
#include "../src/shot.h"
#include "../src/storage.h"
#include "../src/fwcheck.h"
uint32_t fakeMs = 1000;
FakeSerial Serial;
std::map<std::string, std::vector<uint8_t>> fakeFlash;
esp_reset_reason_t fakeReset = ESP_RST_POWERON;
namespace Storage {
    uint16_t saveRun(const ShotRecord&, const uint16_t*, const uint8_t*, int) { return 0; }
    void logShot(const ShotRecord&) {}
}
int fails = 0;
#define CHECK(c) do { bool ok_ = (c); printf("  %s %s\n", ok_ ? "ok  " : "FAIL", #c); if(!ok_) fails++; } while(0)

// one 100 ms sensor window, plus the ticks and screen reads in between
float peak, drop;
void feed(float level, float secs, bool sensor = true) {
    float prev = Shot::elapsedS();
    for(int i = 0; i < lroundf(secs * 10); i++) {
        for(int k = 0; k < 10; k++) {
            fakeMs += 10;
            if(k == 9 && sensor) { VibWindow w = {}; w.ms = fakeMs; w.level = level; w.pumpRatio = 0.5f; Shot::update(w); }
            Shot::tick();
            float e = Shot::elapsedS();
            if(Shot::state() == Shot::RUNNING) peak = max(peak, e);
            if(Shot::state() == Shot::RUNNING || Shot::state() == Shot::RESULT) drop = max(drop, prev - e);
            prev = e;
        }
    }
}
void quiet() { feed(0.05f, 8); Shot::dismissResult(); peak = drop = 0; }
float lastS() { return Shot::last()->durationDs / 10.0f; }

FwCheck::Result checkFile(const char* f, size_t chunk) {
    std::ifstream in(f, std::ios::binary);
    std::vector<uint8_t> d((std::istreambuf_iterator<char>(in)), {});
    FwCheck c; c.reset();
    for(size_t i = 0; i < d.size(); i += chunk) c.feed(&d[i], min(chunk, d.size() - i));
    return c.result();
}

int main(int argc, char** argv) {
    printf("First start\n");
    Store::begin();
    std::string pw = Store::s.apPass;
    CHECK(pw.size() == 8);
    Store::begin();
    CHECK(pw == Store::s.apPass);              // same password after a power-up
    CHECK(Store::s.alertS == 25);

    printf("Update from an older version keeps settings\n");
    Store::s.vibThresh = 0.77f; Store::s.touchCalOk = 1; Store::s.touchCal[2] = -12.5f;
    Store::s.alertS = 0; Store::s.presets[0].greenEndS = 30; Store::s.presets[0].orangeEndS = 25;
    fakeFlash["e61cyd/set"].assign((uint8_t*)&Store::s, (uint8_t*)&Store::s + offsetof(Settings, zoneStyle));
    Store::begin();
    CHECK(fabsf(Store::s.vibThresh - 0.77f) < 1e-6 && Store::s.touchCal[2] == -12.5f);
    CHECK(Store::s.alertS == 0);               // your own choice stays
    CHECK(Store::s.presets[0].orangeEndS == 30);   // backwards limits repaired
    Preset p = {}; p.greenEndS = 20; p.orangeEndS = 15;
    Store::fixZones(p, true); CHECK(p.greenEndS == 15 && p.orangeEndS == 15);

    printf("Warm-up carried over a restart, not over a power cut\n");
    Store::saveWarm(1500); fakeReset = ESP_RST_SW;
    CHECK(Store::takeWarm() == 1500); CHECK(Store::takeWarm() == 0);
    Store::saveWarm(1500); fakeReset = ESP_RST_POWERON;
    CHECK(Store::takeWarm() == 0); fakeReset = ESP_RST_SW; CHECK(Store::takeWarm() == 0);

    fakeFlash.clear(); Store::begin(); Shot::begin();
    printf("28 s shot\n");
    quiet(); feed(1.5f, 28); feed(0.05f, 3);
    printf("  time %.1f, highest shown %.2f, biggest jump back %.2f\n", lastS(), peak, drop);
    CHECK(fabsf(lastS() - 28) < 0.15f); CHECK(!Shot::last()->flush);
    CHECK(peak < 28.4f); CHECK(drop < 0.35f);
    printf("Short dip in the pump (0.6 s) doesn't split the shot\n");
    quiet(); int n = Shot::historyCount(); feed(1.5f, 12); feed(0.05f, 0.6f); feed(1.5f, 15); feed(0.05f, 3);
    CHECK(Shot::historyCount() == n + 1); CHECK(fabsf(lastS() - 27.6f) < 0.15f);
    printf("Sensor cable drops out at 15 s\n");
    quiet(); feed(1.5f, 15); feed(0, 5, false);
    CHECK(Shot::state() != Shot::RUNNING); CHECK(fabsf(lastS() - 15) < 0.2f);
    printf("Flush, long refill, bump\n");
    quiet(); feed(1.5f, 5); feed(0.05f, 3); CHECK(Shot::last()->flush);
    quiet(); feed(1.5f, 75); feed(0.05f, 3); CHECK(Shot::last()->flush && (Shot::last()->flags & REC_REFILL));
    quiet(); n = Shot::historyCount(); feed(1.5f, 0.4f); feed(0.05f, 3); CHECK(Shot::historyCount() == n);
    printf("Manual start and stop with no vibration\n");
    quiet(); Shot::manualStart(); feed(0.05f, 20); CHECK(fabsf(Shot::elapsedS() - 20) < 0.1f);
    Shot::manualStop(); CHECK(fabsf(lastS() - 20) < 0.15f); CHECK(!Shot::last()->flush);

    if(argc > 1) printf("Firmware files\n");
    for(int i = 1; i + 1 < argc; i += 2) {     // <expected 0-3> <file>
        bool ok = true;
        for(size_t c : {1, 3, 5, 7, 1436, 2048}) ok &= checkFile(argv[i + 1], c) == atoi(argv[i]);
        printf("  %s %s -> %s\n", ok ? "ok  " : "FAIL", argv[i + 1], FwCheck::message(checkFile(argv[i + 1], 1436)));
        if(!ok) fails++;
    }
    printf(fails ? "%d FAILED\n" : "All passed\n", fails);
    return fails != 0;
}
