#ifndef _SERIALCONSOLE_H
#define _SERIALCONSOLE_H

/**
 * Line based settings console on the USB serial port.
 * Type "help" for the list of commands.
 */
namespace SerialConsole {
    /**
     * Reads available characters and executes complete lines. Non-blocking.
     */
    void poll();
}

#endif
