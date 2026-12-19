#pragma once

// Minimal read-only web dashboard served on port 80.
//   GET /           -> HTML page (Power / Energy Today tabs)
//   GET /api/state  -> {"online":bool,"age_ms":n,"state":{...MQTT state...}}
class WebUi {
public:
  static void begin();
  // Safe to call often, including while blocked waiting on Modbus
  static void handle();
};
