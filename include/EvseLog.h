#pragma once
#include "config_evse.h"
#include <stdint.h>

// The last changes of the charger's registers, to find out what the unknown
// ones mean. In RAM only. Plain C++, also runs in the PC test.
class EvseLog {
public:
  static constexpr uint8_t POWER = 0xFF; // reg of a power jump

  struct Entry {
    uint32_t ms; // millis() when it was seen
    uint16_t before, after;
    uint8_t reg;
    // Charging power (10 W) in the reading before and in this one
    uint16_t powerBefore, power;
    uint16_t current[3], volt[3]; // 0.1 A, 0.1 V in this reading
  };

  // Not the measurements and the clock, which change all the time, nor the
  // charger's serial number
  static bool skipped(uint8_t reg) {
    return (reg >= 0x02 && reg <= 0x06) || (reg >= 0x0F && reg <= 0x11) ||
           reg == EVSE_REG_RELAY_TEMP || reg == EVSE_REG_ENERGY_TOTAL ||
           reg == EVSE_REG_ENERGY_TODAY || (reg >= 0x26 && reg <= 0x31);
  }

  // Not *this = EvseLog(): a temporary this large may overflow the stack
  void clear() {
    started = false;
    next = used = 0;
  }

  // regs: all EVSE_REG_COUNT registers. The first reading is the reference.
  void add(const uint16_t *regs, uint32_t nowMs) {
    const uint16_t power = regs[EVSE_REG_PHASE_POWER] +
                           regs[EVSE_REG_PHASE_POWER + 1] +
                           regs[EVSE_REG_PHASE_POWER + 2];
    for (uint8_t r = 0; r < EVSE_REG_COUNT; r++) {
      if (skipped(r) || (started && regs[r] == last[r]))
        continue;
      if (started)
        put(regs, nowMs, r, last[r], regs[r], power);
      last[r] = regs[r];
    }
    // Against the last one logged, so that a slow change shows up too
    const int jump = (int)power - loggedPower;
    if (!started) {
      loggedPower = power;
    } else if (jump >= EVSE_LOG_POWER_STEP || jump <= -EVSE_LOG_POWER_STEP) {
      put(regs, nowMs, POWER, 0, 0, power);
      loggedPower = power;
    }
    lastPower = power;
    started = true;
  }

  bool hasValues() const { return started; }
  uint16_t value(uint8_t reg) const { return last[reg]; }
  uint16_t count() const { return used; }
  // 0 = the newest
  const Entry &entry(uint16_t i) const {
    return entries[(next + EVSE_LOG_SIZE - 1 - i) % EVSE_LOG_SIZE];
  }

private:
  void put(const uint16_t *regs, uint32_t nowMs, uint8_t reg, uint16_t before,
           uint16_t after, uint16_t power) {
    Entry &e = entries[next];
    e = {nowMs, before, after, reg, lastPower, power, {}, {}};
    for (int i = 0; i < 3; i++) {
      e.current[i] = regs[EVSE_REG_CURRENT + i];
      e.volt[i] = regs[EVSE_REG_INPUT_VOLT + i];
    }
    next = (next + 1) % EVSE_LOG_SIZE;
    if (used < EVSE_LOG_SIZE)
      used++;
  }

  bool started = false;
  uint16_t lastPower = 0, loggedPower = 0;
  uint16_t last[EVSE_REG_COUNT] = {};
  Entry entries[EVSE_LOG_SIZE] = {};
  uint16_t next = 0, used = 0;
};
