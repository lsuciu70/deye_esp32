#pragma once
#include <Arduino.h>

struct InverterData {
  // PV
  uint16_t pv1Power = 0, pv2Power = 0;
  float pv1Volt = 0, pv2Volt = 0, pv1Curr = 0, pv2Curr = 0;
  float dailyProduction = 0, totalProduction = 0;

  // Battery
  float batTemp = 0, batVolt = 0, batCurr = 0;
  uint16_t batSoc = 0;
  int16_t batPower = 0;
  float dailyBatCharge = 0, dailyBatDischarge = 0;
  float totalBatCharge = 0, totalBatDischarge = 0;

  // Grid
  float gridVoltL1 = 0, gridVoltL2 = 0, gridVoltL3 = 0;
  float gridCurrL1 = 0, gridCurrL2 = 0, gridCurrL3 = 0; // 612-614
  float currentL1 = 0, currentL2 = 0, currentL3 = 0;    // 630-632 (inverter)
  int16_t intCtL1 = 0, intCtL2 = 0, intCtL3 = 0;
  int16_t extCtL1 = 0, extCtL2 = 0, extCtL3 = 0;
  int16_t totalGridPower = 0;
  float dailyEnergyBought = 0, dailyEnergySold = 0;
  float totalEnergyBought = 0, totalEnergySold = 0;
  float totalGridProd = 0;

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
