#pragma once

// Minimal read-only web dashboard, registered on LsuWifi's web server
// (port 80; LsuWifi serves the WiFi setup page at /wifi).
//   GET /           -> HTML page (Power / Energy Today tabs)
//   GET /api/state  -> {"online":bool,"mqtt":"...","age_ms":n,"state":{...}}
//   GET/POST /mqtt  -> MQTT broker settings form
//   GET/POST /update -> firmware update from an uploaded .bin file
class WebUi {
public:
  // Call after LsuWifi.begin()
  static void begin();
};
