#include "net.h"
#include "config.h"
#include "settings.h"
#include "shot.h"
#include "imu.h"
#include "ui.h"
#include "webpage.h"
#include "storage.h"
#include "looks.h"
#include "lookplay.h"
#include "mqtt.h"
#include <stddef.h>
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <Update.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <time.h>

namespace {
    WebServer server(80);
    DNSServer dns;
    bool ap = false;
    bool apAuto = false;        // hotspot started because Wi-Fi failed
    bool staWanted = false;
    bool mdnsOn = false;
    bool timeStarted = false;
    uint32_t staStart = 0;
    bool upd = false;
    bool updBlocked = false;
    int updPct = 0;
    bool restartPending = false;
    uint32_t restartAt = 0;

    // ---------- ntfy ----------
    struct Note { char title[48]; char msg[160]; };
    QueueHandle_t noteQ = nullptr;

    void noteTask(void*) {
        Note n;
        for(;;) {
            if(xQueueReceive(noteQ, &n, portMAX_DELAY) != pdTRUE) continue;
            if(WiFi.status() != WL_CONNECTED || !Store::s.ntfyTopic[0]) continue;
            WiFiClientSecure client;
            client.setInsecure();   // ntfy.sh over TLS without pinning: fine for notifications
            HTTPClient http;
            String url = String("https://ntfy.sh/") + Store::s.ntfyTopic;
            if(http.begin(client, url)) {
                http.addHeader("Title", n.title);
                http.addHeader("Tags", "coffee");
                int code = http.POST((uint8_t*)n.msg, strlen(n.msg));
                Serial.printf("ntfy: %d\r\n", code);
                http.end();
            }
        }
    }

    // ---------- helpers ----------
    bool authOk() {
        if(!Store::s.webPass[0] || ap) return true;
        if(server.authenticate("admin", Store::s.webPass)) return true;
        server.requestAuthentication();
        return false;
    }

    String jsonEscape(const char* s) {
        String o;
        for(; *s; s++) {
            char c = *s;
            if(c == '"' || c == '\\') { o += '\\'; o += c; }
            else if((uint8_t)c < 0x20) o += ' ';
            else o += c;
        }
        return o;
    }

    String csvField(const char* s) {
        String o = "\"";
        for(; *s; s++) {
            if(*s == '"') o += "\"\"";
            else o += *s;
        }
        // stop spreadsheet formula injection
        if(o.length() > 1 && strchr("=+-@", o[1])) o = "\"'" + o.substring(1);
        return o + "\"";
    }

    String timeStr(uint32_t epoch, const char* fmt) {
        if(!epoch) return "";
        time_t t = epoch;
        struct tm tmv;
        localtime_r(&t, &tmv);
        char b[32];
        strftime(b, sizeof(b), fmt, &tmv);
        return b;
    }

    const char* stateName(Shot::State s) {
        switch(s) {
            case Shot::ARMING: return "starting";
            case Shot::RUNNING: return "running";
            case Shot::RESULT: return "done";
            default: return "idle";
        }
    }

    // ---------- handlers ----------
    void handleRoot() {
        server.sendHeader("Cache-Control", "no-store");
        server.send_P(200, "text/html", WEB_PAGE);
    }

    void handleStatus() {
        VibWindow w = Imu::peek();
        ShotStats st = Shot::stats();
        const Preset& p = Store::preset();
        String j = "{";
        j += "\"fw\":\"" FW_VERSION "\"";
        j += ",\"state\":\"" + String(stateName(Shot::state())) + "\"";
        j += ",\"elapsed\":" + String(Shot::elapsedS(), 1);
        j += ",\"flush\":" + String(Shot::lastWasFlush() ? "true" : "false");
        j += ",\"level\":" + String(w.level, 3);
        j += ",\"ratio\":" + String(w.pumpRatio, 2);
        j += ",\"thresh\":" + String(Store::s.vibThresh, 2);
        j += ",\"ap\":" + String(ap ? "true" : "false");
        j += ",\"sensor\":" + String(Imu::present() ? "true" : "false");
        j += ",\"warmupLeft\":" + String(Ui::warmupLeftS());
        j += ",\"onFor\":" + String(Ui::onSinceS());
        j += ",\"preset\":\"" + jsonEscape(p.name) + "\"";
        j += ",\"target\":" + String(p.targetS);
        j += ",\"green\":" + String(p.greenEndS);
        j += ",\"orange\":" + String(p.orangeEndS);
        j += ",\"dose\":" + String(p.doseDg / 10.0f, 1);
        j += ",\"yield\":" + String(p.yieldDg / 10.0f, 1);
        j += ",\"today\":" + String(st.today);
        j += ",\"avg\":" + String(st.avgS, 1);
        j += ",\"sd\":" + String(st.sdS, 1);
        j += ",\"avgScore\":" + String(st.avgScore, 0);
        j += ",\"lifetime\":" + String(Store::c.lifetimeShots);
        j += ",\"flushes\":" + String(Store::c.lifetimeFlushes);
        j += ",\"machine\":\"" + jsonEscape(Store::machineName()) + "\"";
        j += ",\"drip\":" + String(Shot::dripS(), 1);
        j += ",\"manual\":" + String(Shot::manual() ? "true" : "false");
        j += ",\"drift\":" + String(Shot::driftWarning() ? "true" : "false");
        j += ",\"zoneStyle\":" + String(Store::s.zoneStyle);
        j += ",\"zoneWindow\":" + String(Store::s.zoneWindowS);
        j += ",\"card\":\"" + jsonEscape(Storage::sdInfo().c_str()) + "\"";
        j += ",\"flash\":\"" + jsonEscape(Storage::flashInfo().c_str()) + "\"";
        j += ",\"mqtt\":\"" + jsonEscape(Mqtt::status().c_str()) + "\"";
        j += ",\"host\":\"" + Store::hostName() + "\"";
        {
            const Bag* bg = Store::bag();
            j += ",\"bag\":\"" + jsonEscape(bg ? bg->name : "") + "\",\"roastDays\":" + String(Store::daysOffRoast());
        }
        j += ",\"time\":\"" + (Net::timeValid() ? timeStr(time(nullptr), "%H:%M:%S") : String("")) + "\"";
        const ShotRecord* last = Shot::last();
        if(last) {
            j += ",\"last\":{\"s\":" + String(last->durationDs / 10.0f, 1) +
                 ",\"score\":" + String(last->score) + ",\"flush\":" + String(last->flush ? "true" : "false") + "}";
        }
        j += ",\"service\":[";
        for(int i = 0; i < Shot::NUM_SERVICE; i++) {
            if(i) j += ",";
            j += "{\"name\":\"" + String(Shot::serviceName(i)) + "\",\"status\":\"" +
                 jsonEscape(Shot::serviceStatus(i).c_str()) + "\",\"due\":" +
                 String(Shot::serviceDue(i) ? "true" : "false") + "}";
        }
        j += "],\"trace\":[";
        int n = Shot::traceLen();
        const uint8_t* tr = Shot::trace();
        for(int i = 0; i < n; i++) { if(i) j += ","; j += tr[i]; }
        j += "]}";
        server.sendHeader("Cache-Control", "no-store");
        server.send(200, "application/json", j);
    }

    void handleHistory() {
        String j = "[";
        int n = Shot::historyCount();
        for(int i = 0; i < n; i++) {
            ShotRecord r;
            Shot::history(i, r);
            if(i) j += ",";
            j += "{\"t\":\"" + timeStr(r.epoch, "%d %b %H:%M") + "\"";
            j += ",\"s\":" + String(r.durationDs / 10.0f, 1);
            j += ",\"flush\":" + String(r.flush ? "true" : "false");
            j += ",\"score\":" + String(r.flush ? -1 : r.score);
            j += ",\"steady\":" + String(r.steadiness);
            j += ",\"recipe\":\"" + jsonEscape(r.preset < NUM_PRESETS ? Store::s.presets[r.preset].name : "") + "\"";
            j += ",\"bean\":\"" + jsonEscape(r.bean) + "\"";
            j += ",\"grind\":\"" + jsonEscape(r.grind) + "\"";
            j += ",\"taste\":" + String(r.taste);
            j += ",\"yield\":" + String(r.yieldDg / 10.0f, 1);
            j += ",\"dose\":" + String(r.doseDg / 10.0f, 1);
            j += ",\"drip\":" + String(r.dripDs / 10.0f, 1);
            j += ",\"roast\":" + String(r.roastDays);
            j += ",\"target\":" + String(r.targetS);
            j += ",\"rec\":" + String(r.traceId);
            j += ",\"refill\":" + String((r.flags & REC_REFILL) ? "true" : "false");
            j += ",\"manual\":" + String((r.flags & REC_MANUAL) ? "true" : "false");
            j += ",\"machine\":\"" + jsonEscape(r.profile < NUM_PROFILES ? Store::s.prof[r.profile].name : "") + "\"}";
        }
        j += "]";
        server.sendHeader("Cache-Control", "no-store");
        server.send(200, "application/json", j);
    }

    void handleCsv() {
        static const char* TASTE[] = {"", "sour", "balanced", "bitter"};
        String c = "date,time,machine,seconds,type,score,steadiness,recipe,bean,grind,avg_vibration,"
                   "dose_g,yield_g,ratio,first_drip_s,taste,days_off_roast,manual\r\n";
        int n = Shot::historyCount();
        for(int i = n - 1; i >= 0; i--) {   // oldest first
            ShotRecord r;
            Shot::history(i, r);
            c += timeStr(r.epoch, "%Y-%m-%d") + "," + timeStr(r.epoch, "%H:%M:%S") + ",";
            c += csvField(r.profile < NUM_PROFILES ? Store::s.prof[r.profile].name : "") + ",";
            c += String(r.durationDs / 10.0f, 1) + ",";
            c += r.flush ? ((r.flags & REC_REFILL) ? "refill," : "flush,") : "shot,";
            c += r.flush ? String("") : String(r.score);
            c += ",";
            c += r.flush ? String("") : String(r.steadiness);
            c += ",";
            c += csvField(r.preset < NUM_PRESETS ? Store::s.presets[r.preset].name : "") + ",";
            c += csvField(r.bean) + "," + csvField(r.grind) + ",";
            c += String(r.avgVibCenti / 100.0f, 2) + ",";
            c += String(r.doseDg / 10.0f, 1) + ",";
            c += r.yieldDg ? String(r.yieldDg / 10.0f, 1) : String(""); c += ",";
            c += r.yieldDg && r.doseDg ? String((float)r.yieldDg / r.doseDg, 2) : String(""); c += ",";
            c += r.dripDs ? String(r.dripDs / 10.0f, 1) : String(""); c += ",";
            c += TASTE[r.taste & 3]; c += ",";
            c += r.roastDays >= 0 ? String(r.roastDays) : String(""); c += ",";
            c += (r.flags & REC_MANUAL) ? "yes" : "no";
            c += "\r\n";
        }
        server.sendHeader("Content-Disposition", "attachment; filename=\"shot-history.csv\"");
        server.send(200, "text/csv", c);
    }

    void handleGetSettings() {
        Settings& s = Store::s;
        String j = "{";
        auto num = [&](const char* k, float v, int dec) {
            if(j.length() > 1) j += ",";
            j += "\"" + String(k) + "\":" + String(v, dec);
        };
        auto str = [&](const char* k, const char* v) {
            if(j.length() > 1) j += ",";
            j += "\"" + String(k) + "\":\"" + jsonEscape(v) + "\"";
        };
        num("vibThresh", s.vibThresh, 2);
        num("startDebounceMs", s.startDebounceMs, 0);
        num("stopDelayMs", s.stopDelayMs, 0);
        num("flushUnderS", s.flushUnderS, 0);
        num("alertS", s.alertS, 0);
        num("pumpFilter", s.pumpFilter, 0);
        num("pumpRatioMin", s.pumpRatioMin, 2);
        num("pumpHz", s.pumpHz, 0);
        num("theme", s.theme, 0);
        num("rotation", s.rotation, 0);
        num("panel", s.panel, 0);
        num("swapRB", s.swapRB, 0);
        num("invert", s.invert, 0);
        num("brightness", s.brightness, 0);
        num("nightDim", s.nightDim, 0);
        num("nightFrom", s.nightFrom, 0);
        num("nightTo", s.nightTo, 0);
        num("sleepMin", s.sleepMin, 0);
        num("splash", s.splash, 0);
        num("led", s.led, 0);
        num("zoneStyle", s.zoneStyle, 0);
        num("zoneWindowS", s.zoneWindowS, 0);
        num("maxShotS", s.maxShotS, 0);
        num("learnRefill", s.learnRefill, 0);
        num("ledBright", s.ledBright, 0);
        num("beep", s.beep, 0);
        num("autoBright", s.autoBright, 0);
        num("warmupMin", s.warmupMin, 0);
        num("backflushEvery", s.backflushEvery, 0);
        num("descaleDays", s.descaleDays, 0);
        num("gasketDays", s.gasketDays, 0);
        num("preset", s.preset, 0);
        str("tz", s.tz);
        str("ntfyTopic", s.ntfyTopic);
        num("notifyReady", s.notifyReady, 0);
        num("notifyShot", s.notifyShot, 0);
        num("hasPass", s.webPass[0] ? 1 : 0, 0);
        str("bean", s.bean);
        str("grind", s.grind);
        num("stopPct", s.stopPct, 0);
        num("driftWarn", s.driftWarn, 0);
        num("digitSize", s.digitSize, 0);
        num("countdown", s.countdown, 0);
        num("preBeepS", s.preBeepS, 0);
        num("resultHoldS", s.resultHoldS, 0);
        num("coolFlushS", s.coolFlushS, 0);
        num("bfCycles", s.bfCycles, 0);
        num("bfOnS", s.bfOnS, 0);
        num("bfOffS", s.bfOffS, 0);
        num("setupAdvanced", s.setupAdvanced, 0);
        num("sdLog", s.sdLog, 0);
        num("shotFace", s.shotFace, 0);
        num("targetFlash", s.targetFlash, 0);
        num("showLast", s.showLast, 0);
        num("showBest", s.showBest, 0);
        num("homeClock", s.homeClock, 0);
        num("homeLast", s.homeLast, 0);
        num("homeBeans", s.homeBeans, 0);
        num("homeButtons", s.homeButtons, 0);
        num("homeStatus", s.homeStatus, 0);
        num("bigText", s.bigText, 0);
        num("idleMode", s.idleMode, 0);
        num("idleMin", s.idleMin, 0);
        num("wipeLockS", s.wipeLockS, 0);
        {
            String t = ",\"themes\":[";
            for(int i = 0; i < Ui::themeCount(); i++) { if(i) t += ","; t += "\"" + String(Ui::themeName(i)) + "\""; }
            j += t + "]";
        }
        num("mqttOn", s.mqttOn, 0);
        str("mqttHost", s.mqttHost);
        num("mqttPort", s.mqttPort, 0);
        str("mqttUser", s.mqttUser);
        num("hasMqttPass", s.mqttPass[0] ? 1 : 0, 0);
        num("profile", s.profile, 0);
        num("grinderLvl", s.grinderLvl, 2);
        for(int i = 0; i < NUM_PROFILES; i++) {
            char k[16];
            snprintf(k, sizeof(k), "m%dName", i); str(k, s.prof[i].name);
            snprintf(k, sizeof(k), "m%dThresh", i);
            num(k, i == s.profile ? s.vibThresh : s.prof[i].vibThresh, 2);
        }
        num("activeBag", s.activeBag == 255 ? -1 : s.activeBag, 0);
        for(int i = 0; i < NUM_BAGS; i++) {
            char k[16];
            const Bag& b = s.bags[i];
            snprintf(k, sizeof(k), "b%dName", i); str(k, b.name);
            snprintf(k, sizeof(k), "b%dRoaster", i); str(k, b.roaster);
            snprintf(k, sizeof(k), "b%dRoast", i); str(k, timeStr(b.roastEpoch, "%Y-%m-%d").c_str());
            snprintf(k, sizeof(k), "b%dSize", i); num(k, b.sizeG, 0);
            snprintf(k, sizeof(k), "b%dUsed", i); num(k, b.usedDg / 10.0f, 0);
        }
        for(int i = 0; i < NUM_PRESETS; i++) {
            char k[16];
            const Preset& p = s.presets[i];
            snprintf(k, sizeof(k), "p%dName", i); str(k, p.name);
            snprintf(k, sizeof(k), "p%dDose", i); num(k, p.doseDg / 10.0f, 1);
            snprintf(k, sizeof(k), "p%dYield", i); num(k, p.yieldDg / 10.0f, 1);
            snprintf(k, sizeof(k), "p%dTarget", i); num(k, p.targetS, 0);
            snprintf(k, sizeof(k), "p%dGreen", i); num(k, p.greenEndS, 0);
            snprintf(k, sizeof(k), "p%dOrange", i); num(k, p.orangeEndS, 0);
        }
        j += "}";
        server.sendHeader("Cache-Control", "no-store");
        server.send(200, "application/json", j);
    }

    template<typename T>
    void argNum(const char* k, T& dst, float lo, float hi, float scale = 1) {
        if(!server.hasArg(k)) return;
        float v = server.arg(k).toFloat() * scale;
        dst = (T)constrain(v, lo, hi);
    }

    void argStr(const char* k, char* dst, size_t n) {
        if(!server.hasArg(k)) return;
        strlcpy(dst, server.arg(k).c_str(), n);
    }

    void handlePostSettings() {
        if(!authOk()) return;
        Settings& s = Store::s;
        argNum("vibThresh", s.vibThresh, 0.02f, 20.0f);
        argNum("startDebounceMs", s.startDebounceMs, 0, 5000);
        argNum("stopDelayMs", s.stopDelayMs, 250, 5000);
        argNum("flushUnderS", s.flushUnderS, 0, 30);
        argNum("alertS", s.alertS, 0, 60);
        argNum("pumpFilter", s.pumpFilter, 0, 1);
        argNum("pumpRatioMin", s.pumpRatioMin, 0.05f, 0.9f);
        argNum("pumpHz", s.pumpHz, 50, 60);
        argNum("theme", s.theme, 0, Ui::themeCount() - 1);
        argNum("rotation", s.rotation, 0, 1);
        argNum("panel", s.panel, 0, 2);
        argNum("swapRB", s.swapRB, 0, 1);
        argNum("invert", s.invert, 0, 1);
        argNum("brightness", s.brightness, 5, 100);
        argNum("nightDim", s.nightDim, 0, 100);
        argNum("nightFrom", s.nightFrom, 0, 23);
        argNum("nightTo", s.nightTo, 0, 23);
        argNum("sleepMin", s.sleepMin, 0, 60);
        argNum("splash", s.splash, 0, 1);
        argNum("led", s.led, 0, 1);
        argNum("zoneStyle", s.zoneStyle, 0, 1);
        argNum("zoneWindowS", s.zoneWindowS, 1, 10);
        argNum("maxShotS", s.maxShotS, 0, 120);
        argNum("learnRefill", s.learnRefill, 0, 1);
        argNum("ledBright", s.ledBright, 5, 100);
        argNum("beep", s.beep, 0, 2);
        argNum("autoBright", s.autoBright, 0, 2);
        argNum("warmupMin", s.warmupMin, 0, 60);
        argNum("backflushEvery", s.backflushEvery, 0, 300);
        argNum("descaleDays", s.descaleDays, 0, 365);
        argNum("gasketDays", s.gasketDays, 0, 730);
        argNum("preset", s.preset, 0, NUM_PRESETS - 1);
        argStr("tz", s.tz, sizeof(s.tz));
        argStr("ntfyTopic", s.ntfyTopic, sizeof(s.ntfyTopic));
        argNum("notifyReady", s.notifyReady, 0, 1);
        argNum("notifyShot", s.notifyShot, 0, 1);
        if(server.hasArg("webPass") && server.arg("webPass").length()) {
            String pw = server.arg("webPass");
            if(pw == "-") s.webPass[0] = 0;   // "-" removes the password
            else strlcpy(s.webPass, pw.c_str(), sizeof(s.webPass));
        }
        argStr("bean", s.bean, sizeof(s.bean));
        argStr("grind", s.grind, sizeof(s.grind));
        for(int i = 0; i < NUM_PRESETS; i++) {
            char k[16];
            Preset& p = s.presets[i];
            snprintf(k, sizeof(k), "p%dName", i); argStr(k, p.name, sizeof(p.name));
            snprintf(k, sizeof(k), "p%dDose", i); argNum(k, p.doseDg, 0, 999, 10);
            snprintf(k, sizeof(k), "p%dYield", i); argNum(k, p.yieldDg, 0, 1999, 10);
            snprintf(k, sizeof(k), "p%dTarget", i); argNum(k, p.targetS, 10, 60);
            snprintf(k, sizeof(k), "p%dGreen", i); argNum(k, p.greenEndS, 0, 60);
            snprintf(k, sizeof(k), "p%dOrange", i); argNum(k, p.orangeEndS, 0, 60);
        }
        argNum("stopPct", s.stopPct, 30, 100);
        argNum("driftWarn", s.driftWarn, 0, 1);
        argNum("digitSize", s.digitSize, 0, 1);
        argNum("countdown", s.countdown, 0, 1);
        argNum("preBeepS", s.preBeepS, 0, 10);
        argNum("resultHoldS", s.resultHoldS, 0, 120);
        argNum("coolFlushS", s.coolFlushS, 1, 30);
        argNum("bfCycles", s.bfCycles, 1, 10);
        argNum("bfOnS", s.bfOnS, 3, 30);
        argNum("bfOffS", s.bfOffS, 3, 30);
        argNum("setupAdvanced", s.setupAdvanced, 0, 1);
        argNum("sdLog", s.sdLog, 0, 1);
        argNum("shotFace", s.shotFace, 0, 2);
        argNum("targetFlash", s.targetFlash, 0, 1);
        argNum("showLast", s.showLast, 0, 1);
        argNum("showBest", s.showBest, 0, 1);
        argNum("homeClock", s.homeClock, 0, 1);
        argNum("homeLast", s.homeLast, 0, 1);
        argNum("homeBeans", s.homeBeans, 0, 1);
        argNum("homeButtons", s.homeButtons, 0, 1);
        argNum("homeStatus", s.homeStatus, 0, 1);
        argNum("bigText", s.bigText, 0, 1);
        argNum("idleMode", s.idleMode, 0, 2);
        argNum("idleMin", s.idleMin, 1, 60);
        argNum("wipeLockS", s.wipeLockS, 10, 120);
        bool mq = server.hasArg("mqttHost") || server.hasArg("mqttOn");
        argNum("mqttOn", s.mqttOn, 0, 1);
        argStr("mqttHost", s.mqttHost, sizeof(s.mqttHost));
        argNum("mqttPort", s.mqttPort, 1, 65535);
        argStr("mqttUser", s.mqttUser, sizeof(s.mqttUser));
        if(server.hasArg("mqttPass") && server.arg("mqttPass").length()) {
            String pw = server.arg("mqttPass");
            if(pw == "-") s.mqttPass[0] = 0;
            else strlcpy(s.mqttPass, pw.c_str(), sizeof(s.mqttPass));
        }
        if(server.hasArg("apPass") && server.arg("apPass").length() >= 8)
            strlcpy(s.apPass, server.arg("apPass").c_str(), sizeof(s.apPass));
        for(int i = 0; i < NUM_PROFILES; i++) {
            char k[16];
            snprintf(k, sizeof(k), "m%dName", i);
            if(server.hasArg(k) && server.arg(k).length()) argStr(k, s.prof[i].name, sizeof(s.prof[i].name));
        }
        if(server.hasArg("profile")) {
            uint8_t pi = constrain(server.arg("profile").toInt(), 0, NUM_PROFILES - 1);
            Store::switchProfile(pi);
        }
        for(int i = 0; i < NUM_BAGS; i++) {
            char k[16];
            Bag& b = s.bags[i];
            snprintf(k, sizeof(k), "b%dName", i); argStr(k, b.name, sizeof(b.name));
            snprintf(k, sizeof(k), "b%dRoaster", i); argStr(k, b.roaster, sizeof(b.roaster));
            snprintf(k, sizeof(k), "b%dRoast", i);
            if(server.hasArg(k)) {
                struct tm tmv = {};
                if(sscanf(server.arg(k).c_str(), "%d-%d-%d", &tmv.tm_year, &tmv.tm_mon, &tmv.tm_mday) == 3) {
                    tmv.tm_year -= 1900; tmv.tm_mon -= 1; tmv.tm_hour = 12;
                    b.roastEpoch = (uint32_t)mktime(&tmv);
                } else b.roastEpoch = 0;
            }
            snprintf(k, sizeof(k), "b%dSize", i); argNum(k, b.sizeG, 0, 5000);
            snprintf(k, sizeof(k), "b%dUsed", i); argNum(k, b.usedDg, 0, 50000, 10);
        }
        if(server.hasArg("activeBag")) {
            int a = server.arg("activeBag").toInt();
            s.activeBag = (a >= 0 && a < NUM_BAGS && s.bags[a].name[0]) ? a : 255;
        }
        Store::save();
        if(mq) Mqtt::settingsChanged();
        setenv("TZ", s.tz, 1);
        tzset();
        Ui::applyDisplaySettings();
        Ui::wake();
        server.send(200, "application/json", "{\"ok\":true}");
    }

    void handleService() {
        if(!authOk()) return;
        int i = server.arg("item").toInt();
        if(i >= 0 && i < Shot::NUM_SERVICE) Shot::serviceDone(i);
        server.send(200, "application/json", "{\"ok\":true}");
    }

    void handleClearHistory() {
        if(!authOk()) return;
        Shot::clearHistory();
        server.send(200, "application/json", "{\"ok\":true}");
    }

    void handleScan() {
        int n = WiFi.scanNetworks();
        String j = "[";
        for(int i = 0; i < n && i < 20; i++) {
            if(i) j += ",";
            j += "{\"ssid\":\"" + jsonEscape(WiFi.SSID(i).c_str()) + "\",\"rssi\":" + String(WiFi.RSSI(i)) + "}";
        }
        j += "]";
        WiFi.scanDelete();
        server.send(200, "application/json", j);
    }

    void handleWifiSave() {
        if(!authOk()) return;
        String ssid = server.arg("ssid");
        String pass = server.arg("pass");
        if(!ssid.length()) {
            server.send(400, "text/plain", "Network name missing");
            return;
        }
        Store::setWifi(ssid, pass);
        server.send(200, "text/html",
            "<meta name=viewport content='width=device-width'><body style='font-family:sans-serif;padding:20px'>"
            "<h2>Saved</h2><p>The timer restarts and joins your Wi-Fi. Its address shows on the "
            "Wi-Fi tab on the timer. Reconnect your phone to your home Wi-Fi.</p>");
        restartPending = true;
        restartAt = millis() + 1500;
    }

    void handleRestart() {
        if(!authOk()) return;
        server.send(200, "application/json", "{\"ok\":true}");
        restartPending = true;
        restartAt = millis() + 500;
    }

    void handleUpdateDone() {
        if(updBlocked) {
            updBlocked = false;
            server.send(409, "text/plain", "A shot is running. Try again when it has finished.");
            return;
        }
        bool ok = !Update.hasError() && Update.isFinished();
        server.sendHeader("Connection", "close");
        server.send(ok ? 200 : 500, "text/plain", ok ? "OK, restarting" : (Update.hasError() ? Update.errorString() : "No firmware received"));
        upd = false;
        if(ok) {
            restartPending = true;
            restartAt = millis() + 1000;
        }
    }

    void handleUpdateUpload() {
        HTTPUpload& u = server.upload();
        if(u.status == UPLOAD_FILE_START) {
            updBlocked = false;
            if(Store::s.webPass[0] && !ap && !server.authenticate("admin", Store::s.webPass)) {
                return;   // handleUpdateDone answers 401 below via Update error
            }
            Shot::State ss = Shot::state();
            if(ss == Shot::RUNNING || ss == Shot::ARMING) {
                updBlocked = true;        // never update in the middle of a shot
                return;
            }
            upd = true;
            updPct = 0;
            Ui::wake();
            Serial.printf("Update: %s\r\n", u.filename.c_str());
            LookPlay::release();
            if(!Update.begin(UPDATE_SIZE_UNKNOWN, U_FLASH)) Update.printError(Serial);
        } else if(u.status == UPLOAD_FILE_WRITE) {
            if(!upd) return;
            if(Update.write(u.buf, u.currentSize) != u.currentSize) Update.printError(Serial);
            size_t total = server.clientContentLength();
            if(total) updPct = constrain((int)(100.0 * u.totalSize / total), 0, 100);
            static uint32_t lastDraw = 0;
            if(millis() - lastDraw > 300) { lastDraw = millis(); Ui::renderNow(); }
        } else if(u.status == UPLOAD_FILE_END) {
            if(!upd) return;
            if(Update.end(true)) {
                updPct = 100;
                Serial.printf("Update OK: %u bytes\r\n", u.totalSize);
            } else {
                Update.printError(Serial);
            }
        } else if(u.status == UPLOAD_FILE_ABORTED) {
            Update.abort();
            upd = false;
        }
    }

    void handleUpdateDoneAuth() {
        if(Store::s.webPass[0] && !ap && !server.authenticate("admin", Store::s.webPass)) {
            server.requestAuthentication();
            return;
        }
        handleUpdateDone();
    }

    void handleNotFound() {
        if(ap) {   // captive portal: send every unknown address to the setup page
            server.sendHeader("Location", "http://192.168.4.1/", true);
            server.send(302, "text/plain", "");
            return;
        }
        server.send(404, "text/plain", "Not found");
    }

    void handleTestNote() {
        if(!authOk()) return;
        Net::notify("Test from your E61 timer", "Notifications work.");
        server.send(200, "application/json", "{\"ok\":true}");
    }

    // ---------- backup / restore ----------
    void hexOut(String& j, const uint8_t* d, size_t n) {
        static const char* H = "0123456789abcdef";
        j.reserve(j.length() + n * 2 + 8);
        for(size_t i = 0; i < n; i++) { j += H[d[i] >> 4]; j += H[d[i] & 15]; }
    }

    size_t hexIn(const String& h, uint8_t* out, size_t max) {
        size_t n = 0;
        auto v = [](char c) { return c >= 'a' ? c - 'a' + 10 : c >= 'A' ? c - 'A' + 10 : c - '0'; };
        for(size_t i = 0; i + 1 < h.length() && n < max; i += 2) out[n++] = (v(h[i]) << 4) | v(h[i + 1]);
        return n;
    }

    // pull "key":"value" out of the backup file (values are plain hex/numbers)
    String jsonGet(const String& body, const char* key) {
        String k = String("\"") + key + "\":";
        int i = body.indexOf(k);
        if(i < 0) return "";
        i += k.length();
        bool q = body[i] == '"';
        if(q) i++;
        int e = i;
        while(e < (int)body.length() && (q ? body[e] != '"' : (body[e] != ',' && body[e] != '}'))) e++;
        return body.substring(i, e);
    }

    void handleBackup() {
        if(!authOk()) return;
        String j = "{\"kind\":\"e61-cyd-backup\",\"fw\":\"" FW_VERSION "\",\"machine\":\"";
        j += jsonEscape(Store::machineName());
        j += "\",\"settings\":\"";
        {
            // the hotspot password stays on this timer (restore keeps the
            // receiving timer's own anyway)
            Settings cp = Store::s;
            memset(cp.apPass, 0, sizeof(cp.apPass));
            hexOut(j, (const uint8_t*)&cp, sizeof(Settings));
        }
        j += "\",\"counters\":\"";
        hexOut(j, (const uint8_t*)&Store::c, sizeof(Counters));
        const uint8_t* h; size_t hl; int head, count;
        Shot::historyRaw(h, hl, head, count);
        j += "\",\"histHead\":" + String(head) + ",\"histCount\":" + String(count) + ",\"history\":\"";
        hexOut(j, h, hl);
        j += "\"}";
        String name = "e61-backup-" + Store::hostName() + ".json";
        server.sendHeader("Content-Disposition", "attachment; filename=\"" + name + "\"");
        server.send(200, "application/json", j);
    }

    // extra themes (no firmware update needed): GET returns the file, POST replaces it
    void handleThemes() {
        if(server.method() == HTTP_GET) { server.send(200, "application/json", Ui::themesFile()); return; }
        if(!authOk()) return;
        String msg = Ui::setThemes(server.arg("plain"));
        server.send(msg.startsWith("Saved") ? 200 : 400, "text/plain", msg);
    }

    // ---------- looks: files on the card, managed on the Themes tab ----------
    bool shotRunning() { Shot::State s = Shot::state(); return s == Shot::RUNNING || s == Shot::ARMING; }

    void handleLooks() {
        String j = "{\"card\":";
        j += Looks::onCard() ? "true" : "false";
        j += ",\"room\":\"" + jsonEscape(Looks::room().c_str()) + "\",\"active\":" + String(Store::s.look);
        j += ",\"problem\":\"" + jsonEscape(LookPlay::problem()) + "\"";
        j += ",\"lib\":" + String(Store::s.libUrl[0] && Store::s.libCode[0] ? "true" : "false") + ",\"items\":[";
        for(int i = 0; i < Looks::count(); i++) {
            const Looks::Entry& e = Looks::at(i);
            if(i) j += ",";
            j += "{\"num\":" + String(e.num) + ",\"on\":" + (e.on ? "true" : "false") + ",\"size\":" + String(e.size) +
                 ",\"name\":\"" + jsonEscape(e.name) + "\"}";
        }
        j += "]}";
        server.sendHeader("Cache-Control", "no-store");
        server.send(200, "application/json", j);
    }

    void handleLookPic() {
        File f;
        LookHead h;
        if(!Looks::open(server.arg("num").toInt(), f, h) || !h.picLen || !f.seek(h.picOff)) {
            if(f) f.close();
            server.send(404, "text/plain", "No picture");
            return;
        }
        static uint8_t buf[1024];
        size_t left = h.picLen;
        size_t k = f.read(buf, min(left, sizeof(buf)));
        server.sendHeader("X-Content-Type-Options", "nosniff");
        server.setContentLength(left);
        server.send(200, buf[0] == 0x89 ? "image/png" : "image/jpeg", "");
        while(k && server.client().connected()) {
            server.sendContent((const char*)buf, k);
            left -= k;
            k = left ? f.read(buf, min(left, sizeof(buf))) : 0;
        }
        f.close();
    }

    void lookReply(const String& why) {
        Ui::looksChanged();
        server.send(why.length() ? 409 : 200, "text/plain", why.length() ? why : String("OK"));
    }

    void handleLookAct() {
        if(!authOk()) return;
        String act = server.arg("act"), why;
        uint16_t num = server.arg("num").toInt();
        if(shotRunning()) why = "A shot is running. Try again when it has finished";
        else if(act == "on" || act == "off") why = Looks::setOn(num, act == "on");
        else if(act == "delete") why = Looks::remove(num);
        else if(act == "card") { if(!Looks::rescan()) why = "No card found. Use a FAT32 card and push it in until it clicks"; }
        else if(act == "use") {
            if(num && !Looks::verify(num)) why = "This look file is damaged. Delete it and add it again";
            else {
                if(num) why = Looks::setOn(num, true);
                if(!why.length() && Store::s.look != num) { Store::s.look = num; Store::save(); }
            }
        } else why = "Unknown";
        lookReply(why);
    }

    // the library's address and this customer's code; the page itself talks to the library
    void handleLookLib() {
        if(!authOk()) return;
        if(server.method() == HTTP_POST) {
            argStr("url", Store::s.libUrl, sizeof(Store::s.libUrl));
            argStr("code", Store::s.libCode, sizeof(Store::s.libCode));
            Store::save();
        }
        server.sendHeader("Cache-Control", "no-store");
        server.send(200, "application/json", "{\"url\":\"" + jsonEscape(Store::s.libUrl) + "\",\"code\":\"" + jsonEscape(Store::s.libCode) + "\"}");
    }

    String lookWhy;             // what went wrong with the upload, "" = fine so far
    uint16_t lookNum = 0;
    void handleLookUpload() {
        HTTPUpload& u = server.upload();
        if(u.status == UPLOAD_FILE_START) {
            lookNum = 0;
            if(Store::s.webPass[0] && !ap && !server.authenticate("admin", Store::s.webPass)) lookWhy = "Password needed";
            else if(shotRunning()) lookWhy = "A shot is running. Try again when it has finished";
            else lookWhy = Looks::uploadBegin(server.clientContentLength());
        } else if(u.status == UPLOAD_FILE_WRITE) {
            if(!lookWhy.length()) {
                lookWhy = Looks::uploadWrite(u.buf, u.currentSize);
                if(lookWhy.length()) Looks::uploadAbort();
            }
        } else if(u.status == UPLOAD_FILE_END) {
            if(!lookWhy.length()) lookWhy = Looks::uploadEnd(lookNum);
        } else if(u.status == UPLOAD_FILE_ABORTED) Looks::uploadAbort();
    }
    void handleLookUploaded() {
        if(Store::s.webPass[0] && !ap && !server.authenticate("admin", Store::s.webPass)) { server.requestAuthentication(); return; }
        if(!lookNum && !lookWhy.length()) lookWhy = "No file received";
        lookReply(lookWhy);
        lookWhy = "";
        lookNum = 0;
    }

    void handleRestore() {
        if(!authOk()) return;
        String body = server.arg("plain");
        if(jsonGet(body, "kind") != "e61-cyd-backup") { server.send(400, "text/plain", "Not a timer backup file"); return; }
        Shot::State ss = Shot::state();
        if(ss == Shot::RUNNING || ss == Shot::ARMING) { server.send(409, "text/plain", "Shot running"); return; }
        bool onlySettings = server.hasArg("settingsOnly");
        // settings: older/shorter backups fill the start, the rest keeps today's values
        String hs = jsonGet(body, "settings");
        if(hs.length() > 16) {
            Settings tmp = Store::s;
            size_t n = hexIn(hs, (uint8_t*)&tmp, sizeof(Settings));
            if(n >= offsetof(Settings, zoneStyle)) {
                // keep this timer's own touch calibration and hotspot password
                memcpy(tmp.touchCal, Store::s.touchCal, sizeof(tmp.touchCal));
                tmp.touchCalOk = Store::s.touchCalOk;
                tmp.panel = Store::s.panel; tmp.invert = Store::s.invert;      // the screen setting belongs to this board
                tmp.swapRB = Store::s.swapRB; tmp.rotation = Store::s.rotation;
                memcpy(tmp.apPass, Store::s.apPass, sizeof(tmp.apPass));
                Store::s = tmp;
                Store::s.profile = min((int)Store::s.profile, NUM_PROFILES - 1);
            }
        }
        if(!onlySettings) {
            String hc = jsonGet(body, "counters");
            if(hc.length()) { Counters c = Store::c; hexIn(hc, (uint8_t*)&c, sizeof(Counters)); Store::c = c; Store::saveCounters(); }
            String hh = jsonGet(body, "history");
            if(hh.length()) {
                size_t len = hh.length() / 2;
                uint8_t* buf = (uint8_t*)malloc(len);
                if(buf) {
                    hexIn(hh, buf, len);
                    Shot::restoreHistory(buf, len, jsonGet(body, "histHead").toInt(), jsonGet(body, "histCount").toInt());
                    free(buf);
                }
            }
        }
        Store::save();
        server.send(200, "text/plain", "Restored. The timer restarts.");
        restartPending = true;
        restartAt = millis() + 1500;
    }

    // ---------- one shot: recording, edits ----------
    void handleTrace() {
        uint16_t id = server.arg("id").toInt();
        const int MAXN = SHOT_MAX_S * 10;
        uint16_t* lvl = (uint16_t*)malloc(MAXN * sizeof(uint16_t));
        uint8_t* rat = (uint8_t*)malloc(MAXN);
        int n = 0;
        bool ok = lvl && rat && Storage::readRun(id, lvl, rat, n, MAXN);
        if(!ok) {
            free(lvl); free(rat);
            server.send(404, "text/plain", "Recording not kept (only the last ones are)");
            return;
        }
        String c = "seconds,vibration,pump_share\r\n";
        c.reserve(n * 16 + 40);
        char line[32];
        for(int i = 0; i < n; i++) {
            snprintf(line, sizeof(line), "%.1f,%.2f,%.2f\r\n", i / 10.0f, lvl[i] / 100.0f, rat[i] / 255.0f);
            c += line;
        }
        free(lvl); free(rat);
        server.sendHeader("Cache-Control", "no-store");
        server.send(200, "text/csv", c);
    }

    void handleShotEdit() {
        if(!authOk()) return;
        int i = server.arg("i").toInt();
        ShotRecord r;
        if(!Shot::history(i, r)) { server.send(404, "text/plain", "No such shot"); return; }
        if(server.hasArg("delete")) { Shot::remove(i); server.send(200, "application/json", "{\"ok\":true}"); return; }
        if(server.hasArg("taste")) Shot::setTaste(i, constrain(server.arg("taste").toInt(), 0, 3));
        if(server.hasArg("yield")) Shot::setYield(i, (uint16_t)constrain(server.arg("yield").toFloat() * 10, 0.0f, 2000.0f));
        if(server.hasArg("flush")) Shot::setFlush(i, server.arg("flush").toInt() != 0);
        server.send(200, "application/json", "{\"ok\":true}");
    }

    void handleSdFile() {
        fs::File f;
        if(!Storage::sdOpen("/e61/shots.csv", f)) { server.send(404, "text/plain", "No microSD card or no log yet"); return; }
        server.sendHeader("Content-Disposition", "attachment; filename=\"sd-shots.csv\"");
        server.streamFile(f, "text/csv");
        f.close();
    }

    void startServer() {
        server.on("/", HTTP_GET, handleRoot);
        server.on("/api/status", HTTP_GET, handleStatus);
        server.on("/api/history", HTTP_GET, handleHistory);
        server.on("/history.csv", HTTP_GET, handleCsv);
        server.on("/api/settings", HTTP_GET, handleGetSettings);
        server.on("/api/settings", HTTP_POST, handlePostSettings);
        server.on("/api/service", HTTP_POST, handleService);
        server.on("/api/history/clear", HTTP_POST, handleClearHistory);
        server.on("/api/scan", HTTP_GET, handleScan);
        server.on("/api/wifi", HTTP_POST, handleWifiSave);
        server.on("/api/restart", HTTP_POST, handleRestart);
        server.on("/api/notify-test", HTTP_POST, handleTestNote);
        server.on("/update", HTTP_POST, handleUpdateDoneAuth, handleUpdateUpload);
        server.on("/api/backup", HTTP_GET, handleBackup);
        server.on("/api/restore", HTTP_POST, handleRestore);
        server.on("/api/themes", handleThemes);
        server.on("/api/looks", HTTP_GET, handleLooks);
        server.on("/api/looks", HTTP_POST, handleLookAct);
        server.on("/api/looks/pic", HTTP_GET, handleLookPic);
        server.on("/api/looks/lib", handleLookLib);
        server.on("/api/looks/upload", HTTP_POST, handleLookUploaded, handleLookUpload);
        server.on("/api/trace", HTTP_GET, handleTrace);
        server.on("/api/shot", HTTP_POST, handleShotEdit);
        server.on("/sd-shots.csv", HTTP_GET, handleSdFile);
        server.onNotFound(handleNotFound);
        server.begin();
    }

    void startAp(bool automatic) {
        if(ap) return;
        WiFi.mode(WIFI_AP_STA);   // STA side needed for the network scan
        WiFi.softAP(Store::apSsid().c_str(), Store::s.apPass);
        dns.start(53, "*", WiFi.softAPIP());
        ap = true;
        apAuto = automatic;
        Serial.printf("Setup hotspot %s up (password on the timer's Wi-Fi tab), open http://%s\r\n",
                      Store::apSsid().c_str(), WiFi.softAPIP().toString().c_str());
    }

    void stopAp() {
        if(!ap) return;
        dns.stop();
        WiFi.softAPdisconnect(true);
        WiFi.mode(WIFI_STA);
        ap = false;
    }
}

namespace Net {

void begin() {
    noteQ = xQueueCreate(4, sizeof(Note));
    xTaskCreatePinnedToCore(noteTask, "ntfy", 8192, nullptr, 1, nullptr, 1);

    setenv("TZ", Store::s.tz, 1);
    tzset();
    WiFi.persistent(false);
    WiFi.setHostname(Store::hostName().c_str());
    String ssid = Store::wifiSsid();
    if(ssid.length()) {
        staWanted = true;
        WiFi.mode(WIFI_STA);
        WiFi.setAutoReconnect(true);
        WiFi.begin(ssid.c_str(), Store::wifiPass().c_str());
        staStart = millis();
    } else {
        startAp(true);
    }
    startServer();
}

void loop() {
    if(ap) dns.processNextRequest();
    server.handleClient();

    if(staWanted) {
        bool up = WiFi.status() == WL_CONNECTED;
        if(up) {
            if(!timeStarted) {
                configTzTime(Store::s.tz, NTP_SERVER, "time.google.com");
                timeStarted = true;
            }
            if(!mdnsOn && MDNS.begin(Store::hostName().c_str())) {
                MDNS.addService("http", "tcp", 80);
                mdnsOn = true;
            }
            if(ap && apAuto) stopAp();   // home Wi-Fi came back
        } else if(!ap && millis() - staStart > WIFI_CONNECT_TIMEOUT_MS && millis() < 120000) {
            // could not join at power-up: offer the hotspot, keep trying
            startAp(true);
        }
    }

    if(restartPending && (int32_t)(millis() - restartAt) > 0) ESP.restart();
}

bool connected() { return WiFi.status() == WL_CONNECTED; }
bool apMode() { return ap; }
String ip() { return WiFi.localIP().toString(); }
String ssid() { return WiFi.SSID(); }
bool timeValid() { return time(nullptr) > 1700000000; }

void startSetupHotspot() { startAp(false); }

void notify(const String& title, const String& msg) {
    if(!noteQ || !Store::s.ntfyTopic[0]) return;
    Note n;
    strlcpy(n.title, title.c_str(), sizeof(n.title));
    strlcpy(n.msg, msg.c_str(), sizeof(n.msg));
    xQueueSend(noteQ, &n, 0);
}

bool updating() { return upd; }
int updateProgress() { return updPct; }

}
