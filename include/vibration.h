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
     * Mean acceleration per axis (m/s^2) of the last measure() call.
     * At rest this is the gravity vector, used for auto-orientation.
     * Shot detection itself uses the per-axis standard deviation and
     * takes the largest of the three axes, so it does not depend on how
     * the board (or the display content) is rotated.
     */
    void lastMean(float out[3]);

    /**
     * When enabled, every measurement is printed to serial (for tuning).
     */
    void setMonitor(bool enabled);
    bool monitorEnabled();
}

#endif
