// Vibration sensing: GY-521 / MPU6050 on the CYD's CN1 plug (I2C, SDA IO27,
// SCL IO22). A background task samples it at IMU_SAMPLE_HZ and publishes one
// result per 100 ms window (level, 50 Hz pump share).
#pragma once
#include <Arduino.h>

struct VibWindow {
    uint32_t ms;        // millis() at the end of the window
    float level;        // largest per-axis standard deviation (m/s^2)
    float pumpRatio;    // 0..1: share of the vibration at the pump frequency
                        // and its first harmonic (50 + 100 Hz in NZ)
    float gravity[3];   // mean acceleration (m/s^2), for orientation
};

namespace Imu {
    bool begin();               // false if no sensor answered (it keeps retrying)
    bool present();
    uint8_t whoAmI();
    // Copies the newest window. Returns true if it is newer than lastSeq.
    bool latest(VibWindow& out, uint32_t& lastSeq);
    VibWindow peek();
    void setPumpHz(uint8_t hz);
    uint32_t errorCount();
    uint32_t resetCount();      // times the sensor had to be set up again
}
