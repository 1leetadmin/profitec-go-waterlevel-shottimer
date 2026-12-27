// CYD shot timer: pins and defaults.
// Hardware: Guition ESP32-2432S028 "Cheap Yellow Display" (ESP32-WROOM-32,
// 2.8" 320x240 TFT, XPT2046 resistive touch, RGB LED, speaker socket, LDR).
// Vibration: GY-521 (MPU6050) on the CN1 plug.
// See doc/CYD_WIRING.md. Everything here is UNTESTED ON HARDWARE.
#pragma once

#ifndef FW_VERSION
#define FW_VERSION "local"
#endif

// ---------------- Pins (all on the CYD board itself) ----------------
// TFT (HSPI) is set in platformio.ini: SCK 14, MOSI 13, MISO 12, CS 15, DC 2.
#define PIN_TFT_BL 21            // backlight, PWM for brightness
// XPT2046 touch controller, on its own SPI bus (VSPI peripheral)
#define PIN_TOUCH_CLK 25
#define PIN_TOUCH_MOSI 32
#define PIN_TOUCH_MISO 39
#define PIN_TOUCH_CS 33
#define PIN_TOUCH_IRQ 36
// RGB LED on the back (active low: LOW = on)
#define PIN_LED_R 4
#define PIN_LED_G 16
#define PIN_LED_B 17
// Speaker socket (2-pin JST "SPEAK", amplifier input on GPIO26)
#define PIN_SPEAKER 26
// Light sensor (LDR) next to the screen
#define PIN_LDR 34
// CN1 (4-pin JST 1.25 mm): GND, IO22, IO27, 3V3
#define PIN_CN1_IO27 27          // GY-521 SDA
#define PIN_CN1_IO22 22          // GY-521 SCL
// microSD slot (VSPI)
#define PIN_SD_SCK 18
#define PIN_SD_MISO 19
#define PIN_SD_MOSI 23
#define PIN_SD_CS 5

// PWM channels (fixed so the speaker never shares a timer with the LEDs)
#define CH_BL 0
#define CH_LED_R 2
#define CH_LED_G 3
#define CH_LED_B 4
#define CH_SPEAKER 8

// ---------------- Vibration sensor ----------------
#define IMU_SAMPLE_HZ 500        // samples per second
#define IMU_WINDOW 50            // samples per window (100 ms at 500 Hz)

// ---------------- Touch ----------------
#define TOUCH_LONG_MS 800
#define TOUCH_REPEAT_MS 110      // auto-repeat on held +/- buttons
#define TOUCH_REPEAT_DELAY_MS 450
#define TOUCH_MOVE_PX 12         // farther than this = drag, not tap

// ---------------- Shot detection defaults (all changeable on device/web) ----
#define DEF_VIB_THRESH 0.50f
#define DEF_START_DEBOUNCE_MS 2000
#define DEF_STOP_DELAY_MS 1000
#define DEF_FLUSH_UNDER_S 12     // pump runs shorter than this = flush
#define DEF_ALERT_S 0            // flash the screen from this second (0 = off)
#define SHOT_RESULT_HOLD_MS 15000
#define SHOT_MAX_S 120

// ---------------- Machine ----------------
#define DEF_WARMUP_MIN 25
#define DEF_BACKFLUSH_EVERY 50
#define DEF_DESCALE_DAYS 90
#define DEF_GASKET_DAYS 365
#define DEF_PUMP_HZ 50           // NZ mains = 50 Hz

// ---------------- Display ----------------
// Panel: 0 = ILI9341 (one micro-USB port), 1 = ST7789 (boards with micro-USB
// and USB-C; ILI9341 start-up + inverted colours, the common fix), 2 = ST7789
// with its own start-up sequence (try this if 1 looks wrong)
#define DEF_PANEL 0               // ILI9341 start-up, no inversion, MADCTL 0x28: confirmed on Peter's two-USB board
#define DEF_BRIGHTNESS 100
#define DEF_NIGHT_DIM 15
#define DEF_NIGHT_FROM 21
#define DEF_NIGHT_TO 6
#define DEF_SLEEP_MIN 10
#define SPLASH_MS 3000
#define DEF_ROTATION 0           // 0 = landscape, 1 = landscape upside down

// ---------------- Extras ----------------
#define DEF_LED 1                // RGB LED status light on
#define DEF_LED_BRIGHT 40        // percent
#define DEF_BEEP 1               // 0 off, 1 quiet, 2 loud
#define DEF_AUTO_BRIGHT 0        // LDR auto-brightness: 0 off, 1 on, 2 on (reversed)

// ---------------- Wi-Fi ----------------
#define AP_SSID "E61-Timer"
#define AP_PASS "espresso"
#define MDNS_NAME "e61timer"
#define DEF_TZ "NZST-12NZDT,M9.5.0,M4.1.0/3"
#define NTP_SERVER "pool.ntp.org"
#define WIFI_CONNECT_TIMEOUT_MS 20000

// ---------------- History ----------------
#define HISTORY_LEN 50
#define TRACE_LEN 600

// ---------------- Looks library ----------------
#define DEF_LIB_URL "https://e61-looks.1leetadmin.workers.dev"         // https address of the online looks library (see library/)
