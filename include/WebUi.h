#pragma once

// Minimal read-only web dashboard, registered on LsuWifi's web server
// (port 80; LsuWifi serves the WiFi setup page at /wifi).
//   GET /           -> HTML page (Power / Energy Today tabs)
//   GET /api/state  -> {"online":bool,"age_ms":n,"state":{...MQTT state...}}
class WebUi {
public:
  // Call after LsuWifi.begin()
  static void begin();
};
