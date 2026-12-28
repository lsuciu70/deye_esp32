#pragma once
#include "InverterData.h"
#include <stdint.h>

// Register map of the Deye single-phase low-voltage hybrids (SG0xLP1).
// Addresses follow ha-solarman's deye_hybrid.yaml (Deye protocol V118).
// No Arduino code here, so it can be tested on the PC.
namespace SinglePhase {

// Register 0 (device type) of this family
inline bool isDeviceType(uint16_t type) {
  return type == 0x0003 || type == 0x0300;
}

// Some models report the grid and load power in units of 10 W. Not known yet
// for the SUN-8K-SG06LP1-EU-BM3: compare with the inverter's display.
constexpr int32_t AC_POWER_SCALE = 1;

struct Block {
  uint16_t start, count;
};
constexpr Block BLOCKS[] = {
    {70, 17},  // energies
    {90, 8},   // temperatures, total production
    {108, 9},  // daily production, PV voltages and currents
    {150, 23}, // grid, output and load voltages, currents, grid power
    {173, 19}, // inverter and load power, battery, PV power
    {244, 1},  // work mode
    {268, 6},  // time of use SOC
};
constexpr uint8_t BLOCK_COUNT = sizeof(BLOCKS) / sizeof(BLOCKS[0]);
constexpr uint8_t MAX_BLOCK_REGISTERS = 23;

// Register 18: number of PV inputs in the high byte. 3 when it makes no sense:
// an input that does not exist is easier to notice than a missing one.
inline uint8_t pvInputs(uint16_t reg18) {
  const uint8_t n = (reg18 >> 8) & 0x0F;
  return n >= 1 && n <= 4 ? n : 3;
}

// r = the registers of BLOCKS[block]; data.pvInputs must be set already
inline void decode(uint8_t block, const uint16_t *r, InverterData &data) {
  const uint16_t start = BLOCKS[block].start;
  auto u16 = [&](uint16_t reg) { return r[reg - start]; };
  auto s16 = [&](uint16_t reg) { return (int16_t)r[reg - start]; };
  auto u32 = [&](uint16_t low, uint16_t high) {
    return ((uint32_t)u16(high) << 16) | u16(low);
  };
  auto temperature = [&](uint16_t reg) {
    return ((float)u16(reg) - 1000.0f) * 0.1f;
  };

  switch (start) {
  case 70:
    data.dailyBatCharge = u16(70) * 0.1f;
    data.dailyBatDischarge = u16(71) * 0.1f;
    data.totalBatCharge = u32(72, 73) * 0.1f;
    data.totalBatDischarge = u32(74, 75) * 0.1f;
    data.dailyEnergyBought = u16(76) * 0.1f;
    data.dailyEnergySold = u16(77) * 0.1f;
    data.totalEnergyBought = u32(78, 80) * 0.1f; // 79 is the grid frequency
    data.totalEnergySold = u32(81, 82) * 0.1f;
    data.dailyLoadCons = u16(84) * 0.1f;
    data.totalLoadCons = u32(85, 86) * 0.1f;
    break;
  case 90:
    data.dcTemp = temperature(90);
    data.acTemp = temperature(91);
    data.totalProduction = u32(96, 97) * 0.1f;
    break;
  case 108:
    data.dailyProduction = u16(108) * 0.1f;
    data.pv1Volt = u16(109) * 0.1f;
    data.pv1Curr = u16(110) * 0.1f;
    data.pv2Volt = u16(111) * 0.1f;
    data.pv2Curr = u16(112) * 0.1f;
    data.pv3Volt = u16(113) * 0.1f;
    data.pv3Curr = u16(114) * 0.1f;
    data.pv4Volt = u16(115) * 0.1f;
    data.pv4Curr = u16(116) * 0.1f;
    break;
  case 150:
    data.gridVoltL1 = u16(150) * 0.1f;
    data.loadVoltL1 = u16(157) * 0.1f;
    data.gridCurrL1 = s16(162) * 0.01f; // external CT
    data.currentL1 = s16(164) * 0.01f;  // inverter output
    data.intCtL1 = s16(167) * AC_POWER_SCALE;
    data.totalGridPower = s16(169) * AC_POWER_SCALE;
    data.extCtL1 = s16(170) * AC_POWER_SCALE;
    break;
  case 173: {
    data.invL1Power = s16(175); // total
    const int32_t load = s16(178) * AC_POWER_SCALE;
    data.totalLoadPower = data.loadL1Power = load > 0 ? load : 0;
    data.batTemp = temperature(182);
    data.batVolt = u16(183) * 0.01f;
    data.batSoc = u16(184);
    data.pv1Power = u16(186);
    // On models with fewer inputs these registers can hold something else
    data.pv2Power = data.pvInputs >= 2 ? u16(187) : 0;
    data.pv3Power = data.pvInputs >= 3 ? u16(188) : 0;
    data.pv4Power = data.pvInputs >= 4 ? u16(189) : 0;
    data.batPower = s16(190); // > 0 discharging
    data.batCurr = s16(191) * 0.01f;
    break;
  }
  case 244:
    data.workModeRaw = u16(244);
    break;
  case 268:
    for (uint8_t i = 0; i < 6; i++)
      data.touSoc[i] = u16(268 + i);
    break;
  }
}

} // namespace SinglePhase
