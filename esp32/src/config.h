// ESP32 shot timer: pins and defaults.
// Hardware: ESP32 DevKit (ESP32-WROOM-32), 1.8" 128x160 ST7735 TFT (SPI),
// KY-040 rotary encoder, GY-521 (MPU6050, I2C). See doc/ESP32_WIRING.md.
// Everything here is UNTESTED ON HARDWARE until Peter confirms it.
#pragma once

#ifndef FW_VERSION
#define FW_VERSION "local"
#endif

// ---------------- Pins (GPIO numbers as printed on the board) ----------------
// TFT pins are set in platformio.ini (TFT_eSPI needs them at compile time):
//   SCK (SCL on the TFT) = GPIO18, MOSI (SDA on the TFT) = GPIO23,
//   CS = GPIO17, DC (A0/RS) = GPIO16, RST = GPIO4.
// Backlight (BL / LED / BLK on the TFT): PWM for brightness. If your TFT has
// no backlight pin, wire its LED pin to 3V3 and leave this as is.
#define PIN_TFT_BL 32
// GY-521 / MPU6050 on the default I2C pins
#define PIN_I2C_SDA 21
#define PIN_I2C_SCL 22
// KY-040 rotary encoder (internal pull-ups on, the KY-040 also has its own)
#define PIN_ENC_CLK 25
#define PIN_ENC_DT 26
#define PIN_ENC_SW 27

// ---------------- Encoder ----------------
#define ENC_STEPS_PER_DETENT 4   // most KY-040: 4. One click = two steps? use 2
#define ENC_LONG_PRESS_MS 1000   // hold = open menu / save and exit
#define ENC_DEBOUNCE_MS 25

// ---------------- Vibration sensor ----------------
#define IMU_SAMPLE_HZ 500        // samples per second
#define IMU_WINDOW 50            // samples per window (100 ms at 500 Hz)

// ---------------- Shot detection defaults (all changeable on device/web) ----
// MPU6050 reading = largest per-axis standard deviation in m/s^2 over 100 ms.
// The scale differs from the old Waveshare board: run Auto-calibrate once.
#define DEF_VIB_THRESH 0.50f
#define DEF_START_DEBOUNCE_MS 2000
#define DEF_STOP_DELAY_MS 1000
#define DEF_FLUSH_UNDER_S 12     // pump runs shorter than this = flush
#define DEF_ALERT_S 0            // flash the screen from this second (0 = off)
#define SHOT_RESULT_HOLD_MS 15000
#define SHOT_MAX_S 120           // longer runs are logged but capped here

// ---------------- Machine ----------------
#define DEF_WARMUP_MIN 25        // E61 group: about 25 min to heat through
#define DEF_BACKFLUSH_EVERY 50   // shots between backflush reminders
#define DEF_DESCALE_DAYS 90
#define DEF_GASKET_DAYS 365
#define DEF_PUMP_HZ 50           // NZ mains = 50 Hz

// ---------------- Display ----------------
#define DEF_BRIGHTNESS 100       // percent
#define DEF_NIGHT_DIM 15         // percent during night hours
#define DEF_NIGHT_FROM 21        // hour
#define DEF_NIGHT_TO 6           // hour
#define DEF_SLEEP_MIN 10         // backlight off after this long idle (0 = never)
#define SPLASH_MS 3000
#define DEF_ROTATION 0           // 0/2 = portrait, 1/3 = landscape

// ---------------- Wi-Fi ----------------
#define AP_SSID "E61-Timer"
#define AP_PASS "espresso"       // hotspot password (8+ characters)
#define MDNS_NAME "e61timer"     // http://e61timer.local
#define DEF_TZ "NZST-12NZDT,M9.5.0,M4.1.0/3"   // Auckland, DST automatic
#define NTP_SERVER "pool.ntp.org"
#define WIFI_CONNECT_TIMEOUT_MS 20000

// ---------------- History ----------------
#define HISTORY_LEN 50
#define TRACE_LEN 600            // vibration graph points (10 per second, 60 s)
