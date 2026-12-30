#pragma once
#include "EvseData.h"
#include "EvseLog.h"
#include <Arduino.h>

struct EvseSettings {
  String host; // IP address, empty = no charger, nothing runs
  uint32_t loggerSerial;
};

// Talks to the EV charger over WiFi: reads it, and writes only its power limit,
// only when writeLimit() is called.
// The network calls block for seconds when the charger is silent, so they run
// in their own task; everything public here is called from the main loop.
class EvseClient {
public:
  static void begin();
  // Logs online/offline changes. Returns true once per new reading.
  static bool loop();

  static bool enabled();
  static bool online();
  // Last good reading; false when there is none since the settings changed
  static bool lastData(EvseData &data, unsigned long &ageMs);
  // Sends the limit (W; 0 = stop) in the background, followed by a new
  // reading. Not retried: the caller sees the result in that reading.
  static void writeLimit(uint16_t watts);
  static uint32_t writeCount(); // confirmed ones, since the start
  // "disabled", "connecting", "online", or why the last reading failed
  static String status();

  // Copy of the register changes since the start or the last new settings
  static void copyLog(EvseLog &out);

  // Persisted in NVS, applied at once. An empty host disables the module.
  static EvseSettings settings();
  static void setSettings(const String &host, uint32_t loggerSerial);
};
