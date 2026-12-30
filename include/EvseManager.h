#pragma once
#include "EvseController.h"
#include "InverterData.h"
#include <Arduino.h>

// Connects the charger (EvseClient), the inverter readings and the charging
// profile (EvseController). Main loop only.
class EvseManager {
public:
  static void begin(); // starts EvseClient too
  // Returns true when there is something new to publish
  static bool loop();
  // Call after every poll in which all Modbus blocks were read
  static void addInverterSample(const InverterData &data);

  // Profile names: "Free charging" (default), "Solar only", "Local only",
  // "Stop". False for anything else.
  static bool setProfile(const String &name);
  static const char *profileName();
  static const char *statusText();

  // Persisted in NVS, applied at once
  static uint16_t maxPower(); // W
  static uint8_t minSoc();    // %
  static uint8_t stopMinutes(); // Stop turns into Free after this long
  static void setLimits(uint16_t maxPowerW, uint8_t minSocPct,
                        uint8_t stopMin);

  // Last reading plus profile (MQTT state and dashboard), "" without one
  static String stateJson();
};
