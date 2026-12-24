#include "net.h"
#include "config.h"
#include "settings.h"
#include "shot.h"
#include "imu.h"
#include "ui.h"
#include "webpage.h"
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
            j += ",\"grind\":\"" + jsonEscape(r.grind) + "\"}";
        }
        j += "]";
        server.sendHeader("Cache-Control", "no-store");
        server.send(200, "application/json", j);
    }

    void handleCsv() {
        String c = "date,time,seconds,type,score,steadiness,recipe,bean,grind,avg_vibration\r\n";
        int n = Shot::historyCount();
        for(int i = n - 1; i >= 0; i--) {   // oldest first
            ShotRecord r;
            Shot::history(i, r);
            c += timeStr(r.epoch, "%Y-%m-%d") + "," + timeStr(r.epoch, "%H:%M:%S") + ",";
            c += String(r.durationDs / 10.0f, 1) + ",";
            c += r.flush ? "flush," : "shot,";
            c += r.flush ? String("") : String(r.score);
            c += ",";
            c += r.flush ? String("") : String(r.steadiness);
            c += ",";
            c += csvField(r.preset < NUM_PRESETS ? Store::s.presets[r.preset].name : "") + ",";
            c += csvField(r.bean) + "," + csvField(r.grind) + ",";
            c += String(r.avgVibCenti / 100.0f, 2) + "\r\n";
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
        argNum("theme", s.theme, 0, 4);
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
        Store::save();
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
            if(Store::s.webPass[0] && !ap && !server.authenticate("admin", Store::s.webPass)) {
                return;   // handleUpdateDone answers 401 below via Update error
            }
            upd = true;
            updPct = 0;
            Ui::wake();
            Serial.printf("Update: %s\r\n", u.filename.c_str());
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
        server.onNotFound(handleNotFound);
        server.begin();
    }

    void startAp(bool automatic) {
        if(ap) return;
        WiFi.mode(WIFI_AP_STA);   // STA side needed for the network scan
        WiFi.softAP(AP_SSID, AP_PASS);
        dns.start(53, "*", WiFi.softAPIP());
        ap = true;
        apAuto = automatic;
        Serial.printf("Setup hotspot %s up, open http://%s\r\n", AP_SSID, WiFi.softAPIP().toString().c_str());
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
    WiFi.setHostname(MDNS_NAME);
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
            if(!mdnsOn && MDNS.begin(MDNS_NAME)) {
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
