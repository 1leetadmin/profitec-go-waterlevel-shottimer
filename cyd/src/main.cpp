// E61 shot timer, CYD edition.
// Guition ESP32-2432S028 "Cheap Yellow Display" (2.8" 320x240 touch screen)
// + GY-521 (MPU6050) on the CN1 plug.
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
#include "storage.h"
#include "looks.h"
#include "lookplay.h"
#include "mqtt.h"
#include <esp_ota_ops.h>

// New firmware must prove itself: if it crashes or hangs before running
// for a minute, the next restart goes back to the previous version.
extern "C" bool verifyRollbackLater() { return true; }

namespace {
    uint32_t vibSeq = 0;
    bool markedValid = false;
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
            "  beep              test the speaker\r\n"
            "  factory           erase all settings and history\r\n"
            "  restart"));
    }

    void status() {
        VibWindow w = Imu::peek();
        Serial.printf("fw %s, GY-521 %s (WHO_AM_I 0x%02X, errors %lu, re-setups %lu)\r\n", FW_VERSION,
            Imu::present() ? "OK" : "MISSING", Imu::whoAmI(), (unsigned long)Imu::errorCount(), (unsigned long)Imu::resetCount());
        Serial.printf("light sensor %d, free heap %lu\r\n", Extras::ldrRaw(), (unsigned long)ESP.getFreeHeap());
        Serial.printf("vibration %.3f (threshold %.2f), pump share %.0f%%\r\n",
            w.level, Store::s.vibThresh, w.pumpRatio * 100);
        Serial.printf("gravity %.2f %.2f %.2f m/s^2\r\n", w.gravity[0], w.gravity[1], w.gravity[2]);
        Serial.printf("wifi: %s %s, hotspot %s\r\n", Net::connected() ? "connected" : "not connected",
            Net::connected() ? Net::ip().c_str() : "", Net::apMode() ? "on" : "off");
        Serial.printf("shots: lifetime %lu, in history %d\r\n",
            (unsigned long)Store::c.lifetimeShots, Shot::historyCount());
        // the hotspot password is shown on the timer's Wi-Fi tab, never over USB
        Serial.printf("machine %s, host %s.local, hotspot %s\r\n", Store::machineName(),
            Store::hostName().c_str(), Store::apSsid().c_str());
        Serial.printf("storage: %s; microSD %s; MQTT %s\r\n", Storage::flashInfo().c_str(),
            Storage::sdInfo().c_str(), Mqtt::status().c_str());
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
    bool imuOk = Imu::begin();
    Imu::setPumpHz(Store::s.pumpHz);
    if(imuOk) Serial.println("Vibration: GY-521 found on CN1");
    else Serial.println("Vibration: GY-521 NOT FOUND - check CN1: SDA IO27, SCL IO22, 3V3, GND");
    Storage::begin();
    Looks::begin();
    Shot::begin();
    Ui::begin();
    Net::begin();
    Mqtt::begin();
    const esp_partition_t* run = esp_ota_get_running_partition();
    esp_ota_img_states_t st;
    if(run && esp_ota_get_state_partition(run, &st) == ESP_OK && st == ESP_OTA_IMG_PENDING_VERIFY)
        Serial.println("New firmware on trial: it is kept after 60 s without problems");
    else markedValid = true;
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
        Shot::update(w);
        if(Shot::takeEnded()) {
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
    if(Shot::takeEnded()) {
        // closed by tick() (sensor lost / time limit)
        const ShotRecord* r = Shot::last();
        if(r && !r->flush) Serial.printf("Shot %.1f s (closed early)\r\n", r->durationDs / 10.0f);
    }
    if(!markedValid && millis() > 60000) {
        esp_ota_mark_app_valid_cancel_rollback();
        markedValid = true;
        Serial.println("New firmware kept");
    }
    Mqtt::loop();
    Ui::loop();
    LookPlay::loop();
    Extras::loop();
    Net::loop();
    serialLoop();
    delay(5);
}
