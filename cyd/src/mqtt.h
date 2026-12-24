// Home Assistant over MQTT: the timer announces itself (MQTT discovery), so
// it shows up as a device with sensors once Home Assistant's MQTT
// integration (e.g. the Mosquitto add-on) is set up. Off until a broker is
// entered on the web page.
#pragma once
#include <Arduino.h>

namespace Mqtt {
    void begin();
    void loop();
    bool connected();
    String status();          // "off", "connecting", "connected to 192.168.1.5"
    void settingsChanged();   // reconnect with new broker details
}
