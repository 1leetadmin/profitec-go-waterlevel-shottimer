// Settings and counters, saved in the ESP32's flash (NVS / Preferences).
#pragma once
#include <Arduino.h>

#define NUM_PRESETS 4

struct Preset {
    char name[12];
    uint16_t doseDg;     // dose in 0.1 g
    uint16_t yieldDg;    // yield in 0.1 g
    uint8_t targetS;     // target shot time (ring full)
    uint8_t greenEndS;   // green until this second
    uint8_t orangeEndS;  // orange until this second, red after
};

struct Settings {
    // shot detection
    float vibThresh;
    uint16_t startDebounceMs;
    uint16_t stopDelayMs;
    uint8_t flushUnderS;
    uint8_t alertS;
    uint8_t pumpFilter;      // 0 = off, 1 = 50 Hz pump fingerprint on
    float pumpRatioMin;      // fingerprint: share of vibration at pump Hz
    uint8_t pumpHz;
    // look
    uint8_t theme;
    uint8_t rotation;        // 0 = landscape, 1 = landscape upside down
    uint8_t panel;           // 0 ILI9341, 1 ST7789, 2 ST7789 native init (ui.cpp)
    uint8_t swapRB;
    uint8_t invert;
    uint8_t brightness;
    uint8_t nightDim;
    uint8_t nightFrom;
    uint8_t nightTo;
    uint8_t sleepMin;
    uint8_t splash;
    // CYD extras
    uint8_t vibSource;       // 0 auto, 1 GY-521, 2 sensor node (needs restart)
    uint8_t led;             // RGB status LED on/off
    uint8_t ledBright;       // percent
    uint8_t beep;            // 0 off, 1 quiet, 2 loud
    uint8_t autoBright;      // LDR: 0 off, 1 on, 2 on (reversed sensor)
    uint8_t touchCalOk;      // 1 = touchCal below is valid
    float touchCal[6];       // raw -> screen (landscape): x = a*rx+b*ry+c, y = d*rx+e*ry+f
    // machine
    uint8_t warmupMin;
    uint16_t backflushEvery;
    uint16_t descaleDays;
    uint16_t gasketDays;
    // recipe
    uint8_t preset;
    Preset presets[NUM_PRESETS];
    // wi-fi / phone
    char tz[48];
    char ntfyTopic[48];
    uint8_t notifyReady;
    uint8_t notifyShot;
    char webPass[24];        // empty = no password on settings/update
    char bean[32];
    char grind[12];
};

struct Counters {
    uint32_t lifetimeShots;
    uint32_t lifetimeFlushes;
    uint32_t shotsSinceBackflush;
    uint32_t shotsSinceDescale;
    uint32_t shotsSinceGasket;
    uint32_t backflushEpoch;  // 0 = unknown (no clock yet)
    uint32_t descaleEpoch;
    uint32_t gasketEpoch;
};

namespace Store {
    extern Settings s;
    extern Counters c;
    void begin();             // load (or defaults)
    void save();              // settings
    void saveCounters();
    void defaults();
    const Preset& preset();
    // Wi-Fi credentials live apart from the settings blob
    String wifiSsid();
    String wifiPass();
    void setWifi(const String& ssid, const String& pass);
    void clearWifi();
    void factoryReset();
}
