#ifndef _ENCODER_H
#define _ENCODER_H

/**
 * Optional rotary encoder with push switch (EC11 style, or a KY-040 module).
 * See "Rotary encoder" in config.h and doc/BUTTONS.md.
 *
 *   A/B (quadrature) are decoded in interrupts with a state table, so
 *   contact bounce cancels itself out and no step is lost while the main
 *   loop is busy sampling the IMU.
 *   The push switch is debounced like the external buttons.
 *
 * Nothing changes if no encoder is fitted (pins float high on their
 * pull-ups: no turns, no presses).
 */
namespace Encoder {
    /** Sets up the GPIOs. Call once early in setup(). */
    void init();

    /** True if the encoder is enabled in config.h. */
    bool enabled();

    /**
     * Detents turned since the last call: positive = clockwise,
     * negative = counter-clockwise. Clears the count.
     */
    int takeSteps();

    /** Drops any turns counted so far. */
    void clearSteps();

    /** True while the push switch is pressed (debounced; a very short tap
     *  caught by the interrupt is reported once as a short press). */
    bool pushed();

    /** Waits until the push switch is released. */
    void waitRelease();
}

#endif
