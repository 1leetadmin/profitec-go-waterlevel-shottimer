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
    float maxStd = 0;
    for(int axis = 0; axis < 3; axis++) {
        float mean = 0;
        for(int j = 0; j < IMU_N_SAMPLES; j++) mean += acc_xyz[j][axis];
        mean /= IMU_N_SAMPLES;
        meanXyz[axis] = mean;

        float var = 0;
        for(int j = 0; j < IMU_N_SAMPLES; j++) {
            float d = acc_xyz[j][axis] - mean;
            var += d * d;
        }
        float stdDev = sqrtf(var / IMU_N_SAMPLES);
        if(stdDev > maxStd) maxStd = stdDev;
    }

    level = maxStd;
    if(monitor) {
        Serial.printf("vib %.3f %s\r\n", level,
            level > Settings::current.vibThresh ? "ON" : "-");
    }
    return level;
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
