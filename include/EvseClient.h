#pragma once
#include "EvseData.h"
#include <Arduino.h>

struct EvseSettings {
  String host; // IP address, empty = no charger, nothing runs
  uint32_t loggerSerial;
};

// Reads the EV charger over WiFi. Read-only: it never writes to the charger.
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
  // Last reading as JSON (MQTT state and dashboard), "" without one
  static String lastDataJson();
  // "disabled", "connecting", "online", or why the last reading failed
  static String status();

  // Persisted in NVS, applied at once. An empty host disables the module.
  static EvseSettings settings();
  static void setSettings(const String &host, uint32_t loggerSerial);
};
