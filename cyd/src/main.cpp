// E61 shot timer, CYD edition.
// Guition ESP32-2432S028 "Cheap Yellow Display" (2.8" 320x240 touch screen)
// + GY-521 (MPU6050) or the RP2040 sensor node on CN1.
// UNTESTED ON HARDWARE. See doc/CYD.md for the feature list and use.
#include <Arduino.h>
#include "config.h"
#include "settings.h"
#include "imu.h"
#include "touch.h"
#include "extras.h"
#include "shot.h"
#include "ui.h"
#include "net.h"

namespace {
    uint32_t vibSeq = 0;
    bool monitor = false;
    bool backflushWarned = false;
    String line;

    void help() {
        Serial.println(F(
            "Commands:\r\n"
            "  status            current readings and settings\r\n"
            "  vib on|off        print every vibration reading\r\n"
            "  thresh <value>    set the vibration threshold\r\n"
            "  wifi <ssid> <pw>  join a Wi-Fi network (restarts)\r\n"
            "  wifi clear        forget Wi-Fi\r\n"
            "  hotspot           start the setup hotspot\r\n"
            "  rotation 0|1      0 = landscape, 1 = upside down\r\n"
            "  panel 0-2         0 ILI9341, 1 ST7789, 2 ST7789 alt start-up\r\n"
            "  invert 0|1        flip colour inversion\r\n"
            "  touchcal          calibrate the touch screen\r\n"
            "  sensor 0-2        0 auto, 1 GY-521, 2 sensor node (restarts)\r\n"
            "  beep              test the speaker\r\n"
            "  factory           erase all settings and history\r\n"
            "  restart"));
    }

    void status() {
        VibWindow w = Imu::peek();
        Serial.printf("fw %s, sensor %s: %s (WHO_AM_I 0x%02X, errors %lu)\r\n", FW_VERSION,
            Imu::sourceName(), Imu::present() ? "OK" : "MISSING", Imu::whoAmI(), (unsigned long)Imu::errorCount());
        if(Imu::activeSource() == Imu::SRC_NODE) {
            Serial.printf("sensor node: %lu frames, %lu lost\r\n",
                (unsigned long)Imu::nodeFrames(), (unsigned long)Imu::nodeDropped());
        }
        Serial.printf("light sensor %d, free heap %lu\r\n", Extras::ldrRaw(), (unsigned long)ESP.getFreeHeap());
        Serial.printf("vibration %.3f (threshold %.2f), pump share %.0f%%\r\n",
            w.level, Store::s.vibThresh, w.pumpRatio * 100);
        Serial.printf("gravity %.2f %.2f %.2f m/s^2\r\n", w.gravity[0], w.gravity[1], w.gravity[2]);
        Serial.printf("wifi: %s %s, hotspot %s\r\n", Net::connected() ? "connected" : "not connected",
            Net::connected() ? Net::ip().c_str() : "", Net::apMode() ? "on" : "off");
        Serial.printf("shots: lifetime %lu, in history %d\r\n",
            (unsigned long)Store::c.lifetimeShots, Shot::historyCount());
    }

    void command(String cmd) {
        cmd.trim();
        if(!cmd.length()) return;
        int sp = cmd.indexOf(' ');
        String verb = sp < 0 ? cmd : cmd.substring(0, sp);
        String arg = sp < 0 ? "" : cmd.substring(sp + 1);
        arg.trim();
        verb.toLowerCase();
        if(verb == "help" || verb == "?") help();
        else if(verb == "status") status();
        else if(verb == "vib") monitor = arg != "off";
        else if(verb == "thresh") {
            float v = arg.toFloat();
            if(v >= 0.02f && v <= 20) { Store::s.vibThresh = v; Store::save(); }
            Serial.printf("threshold %.2f\r\n", Store::s.vibThresh);
        } else if(verb == "wifi") {
            if(arg == "clear") { Store::clearWifi(); Serial.println("Wi-Fi forgotten"); return; }
            int s2 = arg.indexOf(' ');
            String ssid = s2 < 0 ? arg : arg.substring(0, s2);
            String pw = s2 < 0 ? "" : arg.substring(s2 + 1);
            Store::setWifi(ssid, pw);
            Serial.println("Saved, restarting");
            delay(300);
            ESP.restart();
        } else if(verb == "hotspot") Net::startSetupHotspot();
        else if(verb == "rotation") {
            Store::s.rotation = constrain(arg.toInt(), 0, 1);
            Store::save(); Ui::applyDisplaySettings();
        } else if(verb == "panel") {
            Store::s.panel = constrain(arg.toInt(), 0, 2);
            Store::save(); Ui::applyDisplaySettings();
        } else if(verb == "invert") {
            Store::s.invert = arg.toInt() ? 1 : 0;
            Store::save(); Ui::applyDisplaySettings();
        } else if(verb == "touchcal") {
            Ui::startTouchCalibration();
        } else if(verb == "beep") {
            Extras::testBeep();
        } else if(verb == "sensor") {
            Store::s.vibSource = constrain(arg.toInt(), 0, 2);
            Store::save();
            Serial.println("Saved, restarting");
            delay(300);
            ESP.restart();
        } else if(verb == "factory") {
            Store::factoryReset();
            Shot::clearHistory();
            Serial.println("Erased, restarting");
            delay(300);
            ESP.restart();
        } else if(verb == "restart") ESP.restart();
        else Serial.println("Unknown command, type help");
    }

    void serialLoop() {
        while(Serial.available()) {
            char ch = Serial.read();
            if(ch == '\n' || ch == '\r') {
                command(line);
                line = "";
            } else if(line.length() < 120) {
                line += ch;
            }
        }
    }
}

void setup() {
    Serial.begin(115200);
    delay(50);
    Serial.printf("\r\nE61 shot timer (ESP32) %s\r\n", FW_VERSION);
    Store::begin();
    Touch::begin();
    Extras::begin();
    bool imuOk = Imu::begin(Store::s.vibSource);
    Imu::setPumpHz(Store::s.pumpHz);
    if(imuOk) Serial.println("Vibration: GY-521 found on CN1");
    else if(Imu::activeSource() == Imu::SRC_NODE) Serial.println("Vibration: listening for the sensor node on CN1 (IO27)");
    else Serial.println("Vibration: GY-521 NOT FOUND - check CN1: SDA IO27, SCL IO22, 3V3, GND");
    Shot::begin();
    Ui::begin();
    Net::begin();
    Serial.println("Type help for commands");
}

void loop() {
    VibWindow w;
    while(Imu::latest(w, vibSeq)) {
        if(monitor) {
            Serial.printf("vib %.3f pump %.0f%% %s\r\n", w.level, w.pumpRatio * 100,
                w.level > Store::s.vibThresh ? "ON" : "-");
        }
        if(Ui::calibrating() || Net::updating()) continue;
        if(Shot::update(w)) {
            const ShotRecord* r = Shot::last();
            if(r && !r->flush) {
                Serial.printf("Shot %.1f s, score %d\r\n", r->durationDs / 10.0f, r->score);
                if(Store::s.notifyShot) {
                    char msg[96];
                    snprintf(msg, sizeof(msg), "%.1f s, score %d (%s)", r->durationDs / 10.0f,
                             r->score, Store::preset().name);
                    Net::notify("Shot done", msg);
                }
                bool due = Shot::serviceDue(Shot::BACKFLUSH);
                if(due && !backflushWarned && Store::s.notifyShot) {
                    Net::notify("Backflush due", "Time to backflush the group.");
                }
                backflushWarned = due;
            } else if(r) {
                Serial.printf("Flush %.1f s\r\n", r->durationDs / 10.0f);
            }
        }
        if(Shot::pumpActive()) Ui::wake();
    }
    Shot::tick();
    Ui::loop();
    Extras::loop();
    Net::loop();
    serialLoop();
    delay(5);
}
