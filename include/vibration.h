#ifndef _VIBRATION_H
#define _VIBRATION_H

namespace Vibration {
    /**
     * Reads IMU_N_SAMPLES accelerometer samples and returns the largest
     * per-axis standard deviation (m/s^2). Blocks for about
     * IMU_N_SAMPLES * IMU_READ_DELAY_MS.
     */
    float measure();

    /**
     * Returns true if measure() exceeds the configured threshold.
     */
    bool check();

    /**
     * Last value returned by measure().
     */
    float lastLevel();

    /**
     * When enabled, every measurement is printed to serial (for tuning).
     */
    void setMonitor(bool enabled);
    bool monitorEnabled();
}

#endif
