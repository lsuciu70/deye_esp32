// PC test, no board needed: see "Tests" in README.md
#include "EvseLog.h"
#include <assert.h>
#include <stdio.h>

int main() {
  static EvseLog log;
  uint16_t regs[EVSE_REG_COUNT] = {};
  regs[EVSE_REG_STATE] = 4;
  regs[0x39] = 0x181;
  log.add(regs, 1000);
  assert(log.hasValues() && log.count() == 0);
  // Measurements, clock and serial number are left out
  regs[0x02] = regs[0x11] = regs[EVSE_REG_PHASE_POWER] = 7;
  log.add(regs, 2000);
  assert(log.count() == 0 && log.value(0x02) == 0);
  regs[0x39] = 0x182;
  regs[EVSE_REG_STATE] = 11;
  regs[EVSE_REG_PHASE_POWER + 2] = 340;
  log.add(regs, 3000);
  assert(log.count() == 3); // the power jump comes last
  assert(log.entry(0).reg == EvseLog::POWER && log.entry(0).power == 347);
  assert(log.entry(1).reg == 0x39 && log.entry(1).before == 0x181);
  assert(log.entry(2).reg == EVSE_REG_STATE && log.entry(2).before == 4 &&
         log.entry(2).after == 11 && log.entry(2).ms == 3000);
  assert(log.entry(1).powerBefore == 7 && log.entry(1).power == 347);
  // A slow fall is logged once it adds up to 1 kW
  regs[EVSE_REG_CURRENT] = 74;
  regs[EVSE_REG_INPUT_VOLT + 2] = 2360;
  for (int i = 0; i < 4; i++) {
    regs[EVSE_REG_PHASE_POWER + 2] -= 30;
    log.add(regs, 4000 + i);
  }
  assert(log.count() == 4 && log.entry(0).ms == 4003);
  assert(log.entry(0).current[0] == 74 && log.entry(0).volt[2] == 2360);
  // Full: the oldest ones go
  for (uint16_t i = 1; i <= EVSE_LOG_SIZE + 5; i++) {
    regs[0x3F] = i;
    log.add(regs, i);
  }
  assert(log.count() == EVSE_LOG_SIZE);
  assert(log.entry(0).after == EVSE_LOG_SIZE + 5);
  assert(log.entry(EVSE_LOG_SIZE - 1).after == 6);
  log.clear();
  assert(!log.hasValues() && log.count() == 0);
  puts("EVSE log tests passed");
}
