#include "mqtt.h"
#include "settings.h"
#include "config.h"
#include "shot.h"
#include "imu.h"
#include "ui.h"
#include <WiFi.h>
#include <PubSubClient.h>
#include <esp_mac.h>

namespace {
    WiFiClient net;
    PubSubClient client(net);
    uint32_t lastTry = 0, lastLive = 0, lastSlow = 0;
    bool announced = false;
    Shot::State lastState = Shot::IDLE;
    int lastHistCount = -1;
    String base, devId;

    const char* stateName(Shot::State s) {
        switch(s) {
            case Shot::ARMING: return "starting";
            case Shot::RUNNING: return "running";
            case Shot::RESULT: return "done";
            default: return "idle";
        }
    }

    void makeIds() {
        uint8_t mac[6];
        esp_read_mac(mac, ESP_MAC_WIFI_STA);
        char b[24];
        snprintf(b, sizeof(b), "e61_%02x%02x%02x", mac[3], mac[4], mac[5]);
        devId = b;
        base = "e61timer/" + Store::hostName();
    }

    String device() {
        return String("\"dev\":{\"ids\":[\"") + devId + "\"],\"name\":\"E61 timer " + Store::machineName() +
               "\",\"mf\":\"DIY\",\"mdl\":\"CYD shot timer\",\"sw\":\"" FW_VERSION "\"}";
    }

    // one Home Assistant entity
    void announce(const char* component, const char* key, const char* name, const char* tpl,
                  const char* unit, const char* devClass, const char* icon, const char* topic) {
        String t = String("homeassistant/") + component + "/" + devId + "/" + key + "/config";
        String j = "{\"name\":\"" + String(name) + "\",\"uniq_id\":\"" + devId + "_" + key + "\"";
        j += ",\"stat_t\":\"" + base + "/" + topic + "\"";
        j += ",\"avty_t\":\"" + base + "/avail\"";
        if(tpl && *tpl) j += ",\"val_tpl\":\"" + String(tpl) + "\"";
        if(unit && *unit) j += ",\"unit_of_meas\":\"" + String(unit) + "\"";
        if(devClass && *devClass) j += ",\"dev_cla\":\"" + String(devClass) + "\"";
        if(icon && *icon) j += ",\"ic\":\"" + String(icon) + "\"";
        if(!strcmp(component, "binary_sensor")) j += ",\"pl_on\":\"ON\",\"pl_off\":\"OFF\"";
        j += "," + device() + "}";
        client.publish(t.c_str(), j.c_str(), true);
    }

    void announceAll() {
        announce("sensor", "state", "State", "{{ value_json.state }}", "", "", "mdi:coffee-maker", "state");
        announce("sensor", "time", "Shot time", "{{ value_json.elapsed }}", "s", "duration", "mdi:timer-outline", "state");
        announce("sensor", "last", "Last shot", "{{ value_json.s }}", "s", "duration", "mdi:coffee", "last");
        announce("sensor", "score", "Last score", "{{ value_json.score }}", "", "", "mdi:star", "last");
        announce("sensor", "taste", "Last taste", "{{ value_json.taste }}", "", "", "mdi:emoticon-outline", "last");
        announce("sensor", "today", "Shots today", "{{ value_json.today }}", "", "", "mdi:counter", "stats");
        announce("sensor", "lifetime", "Shots total", "{{ value_json.lifetime }}", "", "", "mdi:counter", "stats");
        announce("sensor", "avg", "Average time", "{{ value_json.avg }}", "s", "duration", "mdi:chart-bell-curve", "stats");
        announce("sensor", "vib", "Vibration", "{{ value_json.level }}", "", "", "mdi:vibrate", "vib");
        announce("binary_sensor", "ready", "Warmed up", "{{ value_json.ready }}", "", "", "mdi:fire", "stats");
        announce("binary_sensor", "service", "Service due", "{{ value_json.due }}", "", "problem", "mdi:wrench", "stats");
        announce("binary_sensor", "drift", "Sensor drift", "{{ value_json.drift }}", "", "problem", "mdi:alert", "stats");
        announced = true;
    }

    void pubState() {
        char b[96];
        snprintf(b, sizeof(b), "{\"state\":\"%s\",\"elapsed\":%.1f,\"machine\":\"%s\"}", stateName(Shot::state()),
                 Shot::elapsedS(), Store::machineName());
        client.publish((base + "/state").c_str(), b, true);
    }

    void pubLast() {
        ShotRecord r;
        for(int i = 0; i < Shot::historyCount(); i++) {
            if(!Shot::history(i, r) || r.flush) continue;
            static const char* T[] = {"none", "sour", "balanced", "bitter"};
            char b[160];
            snprintf(b, sizeof(b), "{\"s\":%.1f,\"score\":%d,\"taste\":\"%s\",\"yield\":%.1f,\"drip\":%.1f,\"bean\":\"%s\"}",
                     r.durationDs / 10.0f, r.score, T[r.taste & 3], r.yieldDg / 10.0f, r.dripDs / 10.0f,
                     "");
            // bean name could hold quotes: send it plain-escaped
            String j = b;
            String bean;
            for(const char* c = r.bean; *c; c++) if(*c != '"' && *c != '\\' && (uint8_t)*c >= 0x20) bean += *c;
            j.replace("\"bean\":\"\"", "\"bean\":\"" + bean + "\"");
            client.publish((base + "/last").c_str(), j.c_str(), true);
            return;
        }
    }

    void pubStats() {
        ShotStats st = Shot::stats();
        char b[200];
        snprintf(b, sizeof(b), "{\"today\":%d,\"lifetime\":%lu,\"avg\":%.1f,\"ready\":\"%s\",\"due\":\"%s\",\"drift\":\"%s\"}",
                 st.today, (unsigned long)Store::c.lifetimeShots, st.avgS,
                 (Store::s.warmupMin == 0 || Ui::warmupLeftS() == 0) ? "ON" : "OFF",
                 Shot::dueCount() ? "ON" : "OFF", Shot::driftWarning() ? "ON" : "OFF");
        client.publish((base + "/stats").c_str(), b, true);
    }

    void pubVib() {
        VibWindow w = Imu::peek();
        char b[48];
        snprintf(b, sizeof(b), "{\"level\":%.3f,\"ratio\":%.2f}", w.level, w.pumpRatio);
        client.publish((base + "/vib").c_str(), b);
    }
}

namespace Mqtt {

void begin() {
    makeIds();
    client.setBufferSize(768);
    client.setKeepAlive(30);
    client.setSocketTimeout(2);       // don't stall the timer if the broker vanishes
}

void settingsChanged() {
    client.disconnect();
    announced = false;
    lastTry = 0;
    makeIds();
}

void loop() {
    if(!Store::s.mqttOn || !Store::s.mqttHost[0] || WiFi.status() != WL_CONNECTED) {
        if(client.connected()) client.disconnect();
        return;
    }
    if(!client.connected()) {
        announced = false;
        // never try during a shot (a stuck connect would freeze the screen)
        Shot::State s = Shot::state();
        if(s == Shot::RUNNING || s == Shot::ARMING) return;
        if(lastTry && millis() - lastTry < 15000) return;
        lastTry = millis();
        client.setServer(Store::s.mqttHost, Store::s.mqttPort);
        String avail = base + "/avail";
        bool ok = Store::s.mqttUser[0]
            ? client.connect(devId.c_str(), Store::s.mqttUser, Store::s.mqttPass, avail.c_str(), 0, true, "offline")
            : client.connect(devId.c_str(), avail.c_str(), 0, true, "offline");
        if(!ok) { Serial.printf("MQTT: can't connect (%d)\r\n", client.state()); return; }
        client.publish(avail.c_str(), "online", true);
        Serial.println("MQTT: connected");
    }
    client.loop();
    if(!announced) { announceAll(); pubState(); pubLast(); pubStats(); }
    Shot::State s = Shot::state();
    uint32_t now = millis();
    if(s != lastState) { lastState = s; pubState(); }
    if((s == Shot::RUNNING || s == Shot::ARMING) && now - lastLive > 1000) { lastLive = now; pubState(); }
    if(Shot::historyCount() != lastHistCount) {
        lastHistCount = Shot::historyCount();
        pubLast(); pubStats();
    }
    if(now - lastSlow > 30000) { lastSlow = now; pubStats(); pubVib(); pubLast(); }
}

bool connected() { return client.connected(); }

String status() {
    if(!Store::s.mqttOn || !Store::s.mqttHost[0]) return "off";
    if(client.connected()) return String("connected to ") + Store::s.mqttHost;
    return String("not connected (") + client.state() + ")";
}

}
