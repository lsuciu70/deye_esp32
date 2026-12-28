// PC test, no board needed: see "Tests" in README.md
#undef NDEBUG
#include "SinglePhase.h"
#include <assert.h>
#include <initializer_list>
#include <math.h>
#include <stdio.h>

static uint16_t regs[300];

static bool near(float a, float b) { return fabsf(a - b) < 0.01f; }

static InverterData decodeAll(uint8_t pvInputs) {
  InverterData d;
  d.phases = 1;
  d.pvInputs = pvInputs;
  for (uint8_t b = 0; b < SinglePhase::BLOCK_COUNT; b++)
    SinglePhase::decode(b, regs + SinglePhase::BLOCKS[b].start, d);
  return d;
}

int main() {
  assert(SinglePhase::isDeviceType(0x0300) && SinglePhase::isDeviceType(3));
  for (uint16_t type : {0, 2, 5, 6, 0x0500, 0x0600})
    assert(!SinglePhase::isDeviceType(type));
  assert(SinglePhase::pvInputs(0x0301) == 3);
  assert(SinglePhase::pvInputs(0x0201) == 2);
  assert(SinglePhase::pvInputs(0) == 3);
  assert(SinglePhase::pvInputs(0x0F01) == 3);
  for (const auto &b : SinglePhase::BLOCKS)
    assert(b.count <= SinglePhase::MAX_BLOCK_REGISTERS);

  regs[70] = 12;    // battery charged today
  regs[71] = 34;
  regs[72] = 0x86A0, regs[73] = 1; // 100000
  regs[74] = 500;
  regs[76] = 56;
  regs[77] = 78;
  regs[78] = 1, regs[79] = 5000, regs[80] = 1; // 65537, around the frequency
  regs[81] = 2, regs[82] = 1;
  regs[84] = 90;
  regs[85] = 3, regs[86] = 1;
  regs[90] = 1250;
  regs[91] = 950; // below zero
  regs[96] = 4, regs[97] = 1;
  regs[108] = 123;
  for (int i = 0; i < 4; i++) {
    regs[109 + 2 * i] = 3000 + i;
    regs[110 + 2 * i] = 50 + i;
    regs[186 + i] = 1000 * (i + 1);
  }
  regs[150] = 2301;
  regs[157] = 2299;
  regs[162] = (uint16_t)-1234;
  regs[164] = 2000;
  regs[167] = (uint16_t)-100;
  regs[169] = (uint16_t)-300;
  regs[170] = (uint16_t)-290;
  regs[175] = 4600;
  regs[178] = 700;
  regs[182] = 1210;
  regs[183] = 5254;
  regs[184] = 87;
  regs[190] = (uint16_t)-2500;
  regs[191] = (uint16_t)-4760;
  regs[244] = 2;
  for (int i = 0; i < 6; i++)
    regs[268 + i] = 20 + i;

  InverterData d = decodeAll(3);
  assert(near(d.dailyBatCharge, 1.2f) && near(d.dailyBatDischarge, 3.4f));
  assert(near(d.totalBatCharge, 10000) && near(d.totalBatDischarge, 50));
  assert(near(d.dailyEnergyBought, 5.6f) && near(d.dailyEnergySold, 7.8f));
  assert(near(d.totalEnergyBought, 6553.7f));
  assert(near(d.totalEnergySold, 6553.8f));
  assert(near(d.dailyLoadCons, 9) && near(d.totalLoadCons, 6553.9f));
  assert(near(d.dcTemp, 25) && near(d.acTemp, -5));
  assert(near(d.totalProduction, 6554) && near(d.dailyProduction, 12.3f));
  assert(near(d.pv1Volt, 300) && near(d.pv1Curr, 5));
  assert(near(d.pv3Volt, 300.2f) && near(d.pv3Curr, 5.2f));
  assert(near(d.gridVoltL1, 230.1f) && near(d.loadVoltL1, 229.9f));
  assert(near(d.gridCurrL1, -12.34f) && near(d.currentL1, 20));
  assert(d.intCtL1 == -100 && d.totalGridPower == -300 && d.extCtL1 == -290);
  assert(d.invL1Power == 4600);
  assert(d.totalLoadPower == 700 && d.loadL1Power == 700);
  assert(near(d.batTemp, 21) && near(d.batVolt, 52.54f) && d.batSoc == 87);
  assert(d.batPower == -2500 && near(d.batCurr, -47.6f));
  assert(d.workModeRaw == 2 && d.touSoc[0] == 20 && d.touSoc[5] == 25);

  // Only the inputs that exist count
  assert(d.pv3Power == 3000 && d.pv4Power == 0 && d.solarPower() == 6000);
  assert(decodeAll(2).solarPower() == 3000);
  assert(decodeAll(4).solarPower() == 10000);

  // A slightly negative load is shown as 0
  regs[178] = (uint16_t)-5;
  assert(decodeAll(3).totalLoadPower == 0);

  puts("single-phase: OK");
}
