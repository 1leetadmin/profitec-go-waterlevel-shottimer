#include <vibration.h>
#include <settings.h>
#include <config.h>
#include <Arduino.h>
#include <QMI8658.h>
#include <settingsmenu.h>

namespace {
    float acc_xyz[IMU_N_SAMPLES][3];
    float level = 0;
    float meanXyz[3] = {0, 0, 0};
    bool monitor = false;

    // Rolling window for the live level in the settings menu
    float liveXyz[IMU_N_SAMPLES][3];
    int liveCount = 0;
    int liveNext = 0;

    // Largest per-axis standard deviation of n samples
    float maxStdDev(const float (*xyz)[3], int n, float meanOut[3]) {
        float maxStd = 0;
        for(int axis = 0; axis < 3; axis++) {
            float mean = 0;
            for(int j = 0; j < n; j++) mean += xyz[j][axis];
            mean /= n;
            if(meanOut) meanOut[axis] = mean;
            float var = 0;
            for(int j = 0; j < n; j++) {
                float d = xyz[j][axis] - mean;
                var += d * d;
            }
            float stdDev = sqrtf(var / n);
            if(stdDev > maxStd) maxStd = stdDev;
        }
        return maxStd;
    }
}

namespace Vibration {

float measure() {
    // Read sensor IMU_N_SAMPLES times
    for(int i = 0; i < IMU_N_SAMPLES; i++) {
        QMI8658_read_acc_xyz(acc_xyz[i]);
        // Catch short BOOT taps while the main loop is busy sampling
        SettingsMenu::sampleButton();
        sleep_ms(IMU_READ_DELAY_MS);
    }

    // Largest standard deviation over the three axes
    level = maxStdDev(acc_xyz, IMU_N_SAMPLES, meanXyz);
    if(monitor) {
        Serial.printf("vib %.3f %s\r\n", level,
            level > Settings::current.vibThresh ? "ON" : "-");
    }
    return level;
}

void liveReset() {
    liveCount = 0;
    liveNext = 0;
}

void liveSample() {
    QMI8658_read_acc_xyz(liveXyz[liveNext]);
    liveNext = (liveNext + 1) % IMU_N_SAMPLES;
    if(liveCount < IMU_N_SAMPLES) liveCount++;
}

bool liveLevel(float& out) {
    if(liveCount < IMU_N_SAMPLES) return false;
    out = maxStdDev(liveXyz, IMU_N_SAMPLES, nullptr);
    return true;
}

bool check() {
    return measure() > Settings::current.vibThresh;
}

void lastMean(float out[3]) {
    out[0] = meanXyz[0];
    out[1] = meanXyz[1];
    out[2] = meanXyz[2];
}

float lastLevel() {
    return level;
}

void setMonitor(bool enabled) {
    monitor = enabled;
}

bool monitorEnabled() {
    return monitor;
}

}
