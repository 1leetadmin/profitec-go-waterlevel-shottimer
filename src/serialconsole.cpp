#include <serialconsole.h>
#include <settings.h>
#include <vibration.h>
#include <themes.h>
#include <orientation.h>
#include <display.h>
#include <Arduino.h>
#include <stdlib.h>
#include <string.h>

namespace {
    char line[48];
    uint8_t lineLen = 0;

    void printHelp() {
        Serial.print(
            "Shot detection settings:\r\n"
            "  show            print current settings\r\n"
            "  thresh <m/s2>   vibration threshold, e.g. thresh 0.5\r\n"
            "  start <ms>      start debounce, e.g. start 2000\r\n"
            "  stop <ms>       stop delay, e.g. stop 1000\r\n"
            "  green <s>       green until this second, e.g. green 20\r\n"
            "  orange <s>      orange until this second (red after), e.g. orange 25\r\n"
            "  target <s>      ring is full at this second, e.g. target 30\r\n"
            "  theme <n>       UI theme 0-4 (Classic Zones Digits Night Mono)\r\n"
            "  alert <s>       screen flashes from this second, 0 = off, e.g. alert 25\r\n"
            "  save            store settings in flash\r\n"
            "  defaults        load defaults (use save to keep them)\r\n"
            "  monitor         toggle live vibration readout for tuning\r\n"
            "Display:\r\n"
            "  rotation <n>    quick test: 0-3 quarter turns, applied and saved\r\n"
            "  rotate <deg>    0, 90, 180 or 270 (use save to keep it)\r\n"
            "  rotate autoa    auto-orient, calibrated to the rotation showing now\r\n"
            "  rotate autob    same, other turning direction (if A turns the wrong way)\r\n"
            "  orient          show gravity reading used for auto-orient\r\n"
            "  splash on|off   logo at power-up (saved straight away)\r\n");
    }

    void execute(char* cmd) {
        char* arg = strchr(cmd, ' ');
        if(arg) {
            *arg++ = '\0';
            while(*arg == ' ') arg++;
        }

        if(strcmp(cmd, "help") == 0 || strcmp(cmd, "?") == 0) {
            printHelp();
        } else if(strcmp(cmd, "show") == 0) {
            Settings::print();
        } else if(strcmp(cmd, "thresh") == 0 && arg && *arg) {
            Settings::current.vibThresh = strtof(arg, nullptr);
            Settings::clamp();
            Settings::print();
        } else if(strcmp(cmd, "start") == 0 && arg && *arg) {
            long v = strtol(arg, nullptr, 10);
            Settings::current.startDebounceMs = v < 0 ? 0 : (v > 65535 ? 65535 : v);
            Settings::clamp();
            Settings::print();
        } else if(strcmp(cmd, "stop") == 0 && arg && *arg) {
            long v = strtol(arg, nullptr, 10);
            Settings::current.stopDelayMs = v < 0 ? 0 : (v > 65535 ? 65535 : v);
            Settings::clamp();
            Settings::print();
        } else if((strcmp(cmd, "green") == 0 || strcmp(cmd, "orange") == 0
                   || strcmp(cmd, "target") == 0 || strcmp(cmd, "theme") == 0
                   || strcmp(cmd, "alert") == 0) && arg && *arg) {
            long v = strtol(arg, nullptr, 10);
            uint8_t b = v < 0 ? 0 : (v > 255 ? 255 : v);
            if(cmd[0] == 'g') Settings::current.greenEndSec = b;
            else if(cmd[0] == 'o') Settings::current.orangeEndSec = b;
            else if(cmd[0] == 't' && cmd[1] == 'a') Settings::current.targetSec = b;
            else if(cmd[0] == 'a') Settings::current.alertSec = b;
            else Settings::current.theme = b;
            Settings::clamp();
            Settings::print();
        } else if(strcmp(cmd, "splash") == 0 && arg
                  && (strcmp(arg, "on") == 0 || strcmp(arg, "off") == 0)) {
            Settings::setSplash(strcmp(arg, "on") == 0);
            Serial.printf("splash %s, saved\r\n", Settings::splashEnabled() ? "on" : "off");
        } else if(strcmp(cmd, "rotation") == 0 && arg && *arg) {
            // Quick test command: rotation 0-3 (quarter turns) or 0/90/180/270,
            // applied at once and saved
            long v = strtol(arg, nullptr, 10);
            if(v >= 0 && v <= 3) v *= 90;
            if(v != 0 && v != 90 && v != 180 && v != 270) {
                Serial.print("use rotation 0, 1, 2 or 3 (or 0/90/180/270)\r\n");
                return;
            }
            Settings::display.autoMode = 0;
            Settings::display.rotation = (uint16_t)v;
            Orientation::calibrate(Settings::display.rotation);
            Settings::save();
            Serial.printf("rotation %ld saved, screen turns now\r\n", v);
        } else if(strcmp(cmd, "rotate") == 0 && arg && *arg) {
            DisplaySettings& d = Settings::display;
            if(strcmp(arg, "autoa") == 0 || strcmp(arg, "autob") == 0) {
                uint16_t now = Display::getRotation();
                d.autoMode = (arg[4] == 'a') ? 1 : 2;
                d.rotation = now;
                if(!Orientation::calibrate(now)) {
                    Serial.print("board is lying flat: auto-orient cannot calibrate here\r\n");
                }
            } else {
                long v = strtol(arg, nullptr, 10);
                if(v != 0 && v != 90 && v != 180 && v != 270) {
                    Serial.print("rotation must be 0, 90, 180 or 270\r\n");
                    return;
                }
                d.autoMode = 0;
                d.rotation = (uint16_t)v;
                Orientation::calibrate(d.rotation);
            }
            Settings::clamp();
            Settings::print();
        } else if(strcmp(cmd, "orient") == 0) {
            Orientation::print();
        } else if(strcmp(cmd, "save") == 0) {
            Settings::save();
            Serial.print("saved\r\n");
        } else if(strcmp(cmd, "defaults") == 0) {
            Settings::resetDefaults();
            Settings::print();
        } else if(strcmp(cmd, "monitor") == 0) {
            Vibration::setMonitor(!Vibration::monitorEnabled());
            Serial.printf("monitor %s\r\n", Vibration::monitorEnabled() ? "on" : "off");
        } else if(cmd[0] != '\0') {
            Serial.printf("unknown command '%s'\r\n", cmd);
            printHelp();
        }
    }
}

namespace SerialConsole {

void poll() {
    while(Serial.available() > 0) {
        char c = (char)Serial.read();
        if(c == '\r' || c == '\n') {
            if(lineLen > 0) {
                line[lineLen] = '\0';
                execute(line);
                lineLen = 0;
            }
        } else if(lineLen < sizeof(line) - 1) {
            line[lineLen++] = (c >= 'A' && c <= 'Z') ? c + ('a' - 'A') : c;
        }
    }
}

}
