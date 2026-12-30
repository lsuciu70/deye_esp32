#pragma once
#include "config_evse.h"
#include <stdint.h>

enum class EvseProfile : uint8_t {
  // The default: set the maximum once, then leave the charger alone
  Free,
  // These two last for one charging session, then it is Free again
  Solar, // only surplus PV, nothing from the house battery or the grid
  Local, // PV and house battery, nothing from the grid
  // Limit 0 while the car is plugged in and a profile is picked. Turns into
  // Free by itself, so the charger is not left unusable. Last: kept in NVS
  Stop,
};

struct EvseInput {
  uint32_t nowMs;
  // Charger
  uint16_t limit; // W, as read back from it
  uint16_t state;
  int32_t evPower; // W
  // Inverter
  bool inverterOk;  // false = no recent data
  int32_t pv;       // W
  int32_t battery;  // W, + discharging
  int32_t grid;     // W, + buying
  int32_t load;     // W, the charger included
  int32_t soc;      // %
};

// Decides the charger's power limit. Plain C++ without Arduino or network
// calls, so it also runs in the PC test (test/test_evse).
class EvseController {
public:
  static constexpr int NO_WRITE = -1;

  void configure(uint16_t maxPowerW, uint8_t minSocPct,
                 uint8_t stopMinutes = EVSE_DEFAULT_STOP_MIN) {
    if (maxPower && maxPower != maxPowerW && profile == EvseProfile::Free)
      limitPending = true;
    maxPower = maxPowerW;
    minSoc = minSocPct;
    stopMs = stopMinutes * 60000UL;
  }
  // Picked by the user
  void choose(EvseProfile p) { begin(p, writesOnce(p), false, true); }
  // Continues after a restart with the values read before it
  void restore(EvseProfile p, bool pending, bool charged) {
    begin(p, writesOnce(p) && pending, charged, false);
  }
  EvseProfile currentProfile() const { return profile; }
  // Free, Stop: their limit still has to be written
  bool isLimitPending() const { return limitPending; }
  // Solar, Local: the car has charged since the profile was chosen
  bool hasCharged() const { return charged; }
  const char *statusText() const { return status; }

  // Call once per charger reading. Returns the limit to write, or NO_WRITE.
  int step(const EvseInput &in);

private:
  static bool writesOnce(EvseProfile p) {
    return p == EvseProfile::Free || p == EvseProfile::Stop;
  }
  void begin(EvseProfile p, bool pending, bool charged, bool chosen);
  struct Timer {
    bool running = false;
    uint32_t since = 0;
    // True once the condition has held for ms
    bool held(bool condition, uint32_t now, uint32_t ms) {
      if (!condition) {
        running = false;
        return false;
      }
      if (!running) {
        running = true;
        since = now;
      }
      return now - since >= ms;
    }
  };

  int write(int limit, uint32_t now) {
    written = true;
    lastWrite = now;
    return limit;
  }
  bool writeAllowed(uint32_t now, uint32_t gap) const {
    return !written || now - lastWrite >= gap;
  }
  int stop(const EvseInput &in, uint32_t restartDelay) {
    if (!writeAllowed(in.nowMs, EVSE_DECREASE_GAP_MS))
      return NO_WRITE;
    startDelay = restartDelay;
    startTimer.running = lowTimer.running = false;
    return write(0, in.nowMs);
  }

  EvseProfile profile = EvseProfile::Free;
  uint16_t maxPower = 0;
  uint8_t minSoc = 0;
  bool limitPending = false, charged = false;
  const char *status = "Checking";
  char stopText[48] = "";
  uint32_t stopMs = EVSE_DEFAULT_STOP_MIN * 60000UL;

  bool haveAverage = false;
  float surplus = 0, house = 0, grid = 0;
  bool socBlocked = false;
  Timer startTimer, lowTimer, endTimer, stopTimer;
  uint32_t startDelay = EVSE_RESTART_DELAY_MS;
  bool written = false;
  uint32_t lastWrite = 0;
  // Local only: the highest limit that did not pull from the grid
  bool capped = false;
  int32_t cap = 0;
  uint32_t cappedAt = 0;
};
