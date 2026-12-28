#pragma once

// Minimal read-only web dashboard, registered on LsuWifi's web server
// (port 80; LsuWifi serves the WiFi setup page at /wifi).
//   GET /           -> HTML page (Power / Energy Today tabs)
//   GET /api/state  -> {"online":bool,"mqtt":"...","age_ms":n,"state":{...},
//                     "evse":null|{"online":bool,"age_ms":n,"data":{...}}}
//   GET/POST /mqtt  -> MQTT broker settings form
//   GET/POST /evse  -> EV charger settings form
//   GET/POST /update -> firmware update from an uploaded .bin file

// Same links on top of the /wifi, /mqtt, /evse and /update pages
#define SETUP_NAV_HTML                                                         \
  "<nav><a href=\"/\">&larr; Dashboard</a><a href=\"/wifi\">WiFi</a>"          \
  "<a href=\"/mqtt\">MQTT</a><a href=\"/evse\">EV</a><a href=\"/update\">Update</a></nav>"

class WebUi {
public:
  // Call after LsuWifi.begin()
  static void begin();
};
