// Vibration sensing. Two sources, both on the CYD's CN1 connector:
//  * GY-521 / MPU6050 over I2C (SDA IO27, SCL IO22), sampled here at 500 Hz
//  * the RP2040 "sensor node" over UART (node TX -> IO27), which streams
//    raw accelerometer samples at 500 Hz in the same units.
// Either way the same 100 ms window maths (level, 50 Hz pump share) runs here.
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
    enum Source { SRC_AUTO, SRC_GY521, SRC_NODE };
    bool begin(uint8_t source); // false if no sensor answered (yet)
    uint8_t activeSource();     // SRC_GY521 or SRC_NODE
    const char* sourceName();
    uint32_t nodeFrames();      // valid frames from the sensor node
    uint32_t nodeDropped();     // frames lost (sequence gaps / bad checksum)
    bool present();
    uint8_t whoAmI();
    // Copies the newest window. Returns true if it is newer than lastSeq.
    bool latest(VibWindow& out, uint32_t& lastSeq);
    VibWindow peek();
    void setPumpHz(uint8_t hz);
    uint32_t errorCount();
}
