#ifndef _ORIENTATION_H
#define _ORIENTATION_H

#include <stdint.h>

/**
 * Display rotation, manual or automatic from the IMU gravity vector.
 *
 * Auto-orient never runs during a shot: the main loop only feeds it while
 * the pump has been quiet for ORIENT_IDLE_MS, it only uses samples whose
 * vibration level is well below the shot threshold, it low-pass filters the
 * gravity vector, and a new rotation must hold for ORIENT_STABLE_MS before it
 * is applied. The timer routine does not call it at all.
 *
 * Auto mode is calibrated against one known-good rotation: when it is saved
 * in the menu, the rotation showing when the menu was opened and the current
 * gravity direction are stored. Turning the board by 90 degrees then turns the
 * picture by 90 degrees. "Auto A" and "Auto B" differ only in which way that
 * turn goes; one of them matches the board's sensor.
 */
namespace Orientation {
    /**
     * Applies the stored display settings at boot.
     */
    void begin();

    /**
     * Feeds the latest IMU measurement (Vibration::measure()). Call once per
     * main-loop pass. idle must be true only while no shot is running and the
     * pump has been quiet for a while.
     * Returns true if the display rotation was changed and the screen must be
     * cleared and redrawn.
     */
    bool update(bool idle);

    /**
     * Rotation that the current settings ask for right now.
     */
    uint16_t targetRotation();

    /**
     * Stores the current gravity direction together with a rotation that
     * looks right in this position. Measures the IMU for about half a second.
     * Returns false if the board is lying (nearly) flat, where the direction
     * cannot be told.
     */
    bool calibrate(uint16_t rotationThatLooksRight);

    /**
     * Prints the filtered gravity vector and angle to serial.
     */
    void print();
}

#endif
