#pragma once
#include <stdint.h>

// One complete reading of the EV charger
struct EvseData {
  uint16_t state = 0;          // EVSE_STATE_*
  uint16_t stopReason = 0;     // why the last session stopped
  uint16_t powerLimit = 0;     // W, the limit set on the charger
  uint16_t sessionLimit = 0;   // W, granted to the current session
  uint32_t power = 0;          // W, all phases
  uint16_t phasePower[3] = {}; // W
  float current[3] = {};       // A
  float inputVolt[3] = {};     // V
  float energyToday = 0;       // kWh
  uint16_t energyTotal = 0;    // kWh
  int16_t relayTemp[2] = {};   // °C
};
