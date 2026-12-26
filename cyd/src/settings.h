// Settings and counters, saved in the ESP32's flash (NVS / Preferences).
#pragma once
#include <Arduino.h>

#define NUM_PRESETS 4
#define NUM_PROFILES 2
#define NUM_BAGS 6

struct Preset {
    char name[12];
    uint16_t doseDg;     // dose in 0.1 g
    uint16_t yieldDg;    // yield in 0.1 g
    uint8_t targetS;     // target shot time (ring full)
    uint8_t greenEndS;   // green until this second
    uint8_t orangeEndS;  // orange until this second, red after
};

// per-machine calibration (Rocket / VBM): one timer per machine, same firmware
struct Profile {
    char name[12];
    float vibThresh;
    float pumpRatioMin;
    uint8_t pumpFilter;
    float shotLvl, refillLvl;
    uint16_t shotLvlN, refillLvlN;
    float baseline;          // usual pump vibration of a shot (drift warning)
    uint16_t baselineN;
};

struct Bag {                 // a bag of beans
    char name[24];
    char roaster[16];
    uint32_t roastEpoch;     // roast date (0 = unknown)
    uint16_t sizeG;          // bag size in grams (0 = unknown)
    uint32_t usedDg;         // dose used so far, 0.1 g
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
    uint8_t reserved1;       // unused (kept so saved settings stay valid)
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
    // ---- added in cyd-r4. New fields ALWAYS go at the end: older saved
    // settings are loaded as a prefix, so nothing is lost on an update. ----
    uint8_t zoneStyle;       // 0 = around the target, 1 = fixed (green/orange until)
    uint8_t zoneWindowS;     // "around the target": orange from target - this
    uint8_t maxShotS;        // longer pump runs are boiler refills, not shots (0 = off)
    uint8_t learnRefill;     // learn shot vs refill vibration from your corrections
    float shotLvl;           // learned average vibration of real shots
    float refillLvl;         // learned average vibration of refills / flushes > flushUnderS
    uint16_t shotLvlN;
    uint16_t refillLvlN;
    // ---- added in cyd-r5 ----
    uint8_t profile;         // which machine this timer is on (index into prof)
    Profile prof[NUM_PROFILES];
    uint8_t stopPct;         // stop threshold = start threshold x this % (hysteresis)
    float grinderLvl;        // loudest grinder vibration seen in calibration (0 = not measured)
    float baseline;          // usual pump vibration of a shot (active profile)
    uint16_t baselineN;
    uint8_t driftWarn;       // 1 = warn when the pump vibration drifts
    uint8_t digitSize;       // 0 normal, 1 huge
    uint8_t countdown;       // 1 = count down to the target
    uint8_t preBeepS;        // beep this many seconds before the target (0 = off)
    uint8_t resultHoldS;     // keep the result this long (0 = until the next shot or a tap)
    uint8_t coolFlushS;      // cooling-flush timer length
    uint8_t bfCycles;        // backflush guide: cycles per phase
    uint8_t bfOnS;
    uint8_t bfOffS;
    uint8_t setupAdvanced;   // Setup shows all rows
    Bag bags[NUM_BAGS];
    uint8_t activeBag;       // 255 = none
    char apPass[16];         // setup hotspot password (random per timer)
    uint8_t mqttOn;
    char mqttHost[40];
    uint16_t mqttPort;
    char mqttUser[24];
    char mqttPass[32];
    uint8_t sdLog;           // also log to the microSD card when one is fitted
    // ---- added in cyd-r7 ----
    uint8_t shotFace;        // 0 ring, 1 E61 gauge, 2 minimal (seconds only)
    uint8_t targetFlash;     // flash the whole screen when the target is reached
    uint8_t showLast;        // last shot's time in small digits while brewing
    uint8_t showBest;        // best shot's graph behind the live one
    uint8_t firstRunDone;    // walkthrough finished or skipped
    uint8_t homeClock;       // Home screen parts on/off
    uint8_t homeLast;
    uint8_t homeBeans;
    uint8_t homeButtons;
    uint8_t homeStatus;
    uint8_t bigText;         // high contrast, large text
    uint8_t idleMode;        // 0 off, 1 big clock, 2 logo
    uint8_t idleMin;         // minutes without touch or pump before the idle screen
    uint8_t wipeLockS;       // screen lock length for wiping down
    // ---- added for the Themes page ----
    uint16_t look;           // number of the look file drawn during a shot (0 = the shot face)
    char libUrl[80];         // online looks library, https://...
    char libCode[20];        // this customer's code for it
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
    // colour zone for a running time: 0 green, 1 orange, 2 red
    int zoneOf(float t);
    // colour for a finished shot: 0 on target, 1 a bit off, 2 well off
    int resultZoneOf(float t);
    // machine profiles: save the active calibration into its slot / switch
    void storeProfile();
    void switchProfile(uint8_t i);
    const char* machineName();
    String hostName();       // e61-rocket (mDNS / Wi-Fi host name)
    String apSsid();         // E61-Rocket-1A2B
    // beans
    const Bag* bag();        // active bag or nullptr
    int daysOffRoast();      // -1 = unknown
    // Wi-Fi credentials live apart from the settings blob
    String wifiSsid();
    String wifiPass();
    void setWifi(const String& ssid, const String& pass);
    void clearWifi();
    void factoryReset();
}
