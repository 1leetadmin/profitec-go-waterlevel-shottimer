// Wi-Fi (home network or setup hotspot), clock (NTP), web dashboard,
// wireless updates and ntfy phone notifications.
#pragma once
#include <Arduino.h>

namespace Net {
    void begin();
    void loop();
    bool connected();        // joined the home Wi-Fi
    bool apMode();           // setup hotspot running
    String ip();
    String ssid();
    bool timeValid();
    void startSetupHotspot();
    // Phone notification through ntfy.sh (does nothing if no topic is set)
    void notify(const String& title, const String& msg);
    bool updating();         // a wireless update is being received
    int updateProgress();    // 0..100
}
