#pragma once
#include <stdint.h>

struct InverterData {
  // What the inverter is, read once after boot. The single-phase values are in
  // the L1 fields.
  uint16_t deviceType = 0;  // register 0
  uint8_t phases = 3;
  uint8_t pvInputs = 2;
  uint32_t ratedPower = 0; // W, single-phase only

  // PV
  uint16_t pv1Power = 0, pv2Power = 0;
  float pv1Volt = 0, pv2Volt = 0, pv1Curr = 0, pv2Curr = 0;
  uint16_t pv3Power = 0, pv4Power = 0; // single-phase only
  float pv3Volt = 0, pv4Volt = 0, pv3Curr = 0, pv4Curr = 0;
  int32_t solarPower() const {
    return (int32_t)pv1Power + pv2Power + pv3Power + pv4Power;
  }
  float dailyProduction = 0, totalProduction = 0;

  // Battery
  float batTemp = 0, batVolt = 0, batCurr = 0;
  uint16_t batSoc = 0;
  int16_t batPower = 0;
  float dailyBatCharge = 0, dailyBatDischarge = 0;
  float totalBatCharge = 0, totalBatDischarge = 0;

  // Grid
  float gridVoltL1 = 0, gridVoltL2 = 0, gridVoltL3 = 0;
  float gridCurrL1 = 0, gridCurrL2 = 0, gridCurrL3 = 0; // 613-615
  float currentL1 = 0, currentL2 = 0, currentL3 = 0;    // 630-632 (inverter)
  int16_t intCtL1 = 0, intCtL2 = 0, intCtL3 = 0;
  int16_t extCtL1 = 0, extCtL2 = 0, extCtL3 = 0;
  int16_t totalGridPower = 0;
  float dailyEnergyBought = 0, dailyEnergySold = 0;
  float totalEnergyBought = 0, totalEnergySold = 0;

  // Load
  float loadVoltL1 = 0, loadVoltL2 = 0, loadVoltL3 = 0;
  uint16_t loadL1Power = 0, loadL2Power = 0, loadL3Power = 0,
           totalLoadPower = 0;
  float dailyLoadCons = 0, totalLoadCons = 0;

  // Inverter Internal
  int16_t invL1Power = 0, invL2Power = 0, invL3Power = 0;
  float dcTemp = 0, acTemp = 0;

  // Settings
  uint16_t workModeRaw = 0;
  uint16_t touSoc[6] = {0};

  // Diagnostics
  uint8_t modbusFailedBlocks = 0;
};
