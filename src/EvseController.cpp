#include "EvseController.h"
#include <algorithm>
#include <stdio.h>

void EvseController::begin(EvseProfile p, bool pending, bool hasCharged,
                           bool chosen) {
  profile = p;
  limitPending = pending;
  charged = hasCharged;
  haveAverage = socBlocked = capped = false;
  startTimer.running = lowTimer.running = endTimer.running = false;
  stopTimer.running = false;
  // The gap between writes is not for someone waiting next to the car
  if (chosen)
    written = false;
  // Someone who just picked a profile should not wait for the full delay
  startDelay = chosen ? EVSE_FIRST_START_DELAY_MS : EVSE_RESTART_DELAY_MS;
  status = "Checking";
}

int EvseController::step(const EvseInput &in) {
  if (profile == EvseProfile::Stop) {
    if (stopTimer.held(true, in.nowMs, stopMs)) {
      begin(EvseProfile::Free, true, false, false);
    } else {
      if (limitPending && in.limit == 0)
        limitPending = false;
      if (limitPending) {
        status = "Stopping";
        return writeAllowed(in.nowMs, EVSE_DECREASE_GAP_MS)
                   ? write(0, in.nowMs)
                   : NO_WRITE;
      }
      const uint32_t left = stopMs - (in.nowMs - stopTimer.since);
      snprintf(stopText, sizeof(stopText), "Stopped, Free charging in %u min",
               (unsigned)((left + 59999) / 60000));
      status = stopText;
      return NO_WRITE;
    }
  }

  if (profile != EvseProfile::Free) {
    // The car stopped although it was allowed to charge: full, unplugged or
    // stopped by its owner. Our own pauses (limit 0) do not count.
    const bool charging = in.state == EVSE_STATE_CHARGING;
    if (charging)
      charged = true;
    const bool ending = charged && !charging && in.limit > 0;
    if (endTimer.held(ending, in.nowMs, EVSE_SESSION_END_MS)) {
      begin(EvseProfile::Free, true, false, false);
    } else if (ending) {
      // Nothing is drawn now; a pause here would hide the end of the session
      status = "Car stopped, ending the session";
      haveAverage = false;
      lowTimer.running = false;
      return NO_WRITE;
    }
  }

  if (profile == EvseProfile::Free) {
    status = "Maximum power, no control";
    if (limitPending && in.limit == maxPower)
      limitPending = false;
    if (!limitPending || !writeAllowed(in.nowMs, EVSE_DECREASE_GAP_MS))
      return NO_WRITE;
    return write(maxPower, in.nowMs);
  }

  const bool local = profile == EvseProfile::Local;
  const bool on = in.limit > 0;

  if (!in.inverterOk) {
    status = "Stopped: no inverter data";
    haveAverage = false;
    startTimer.running = lowTimer.running = false;
    return on ? stop(in, EVSE_RESTART_DELAY_MS) : NO_WRITE;
  }

  // What the car could use: its own power plus what now goes into the battery
  // and the grid, minus what comes out of them. Measured, so the inverter's
  // losses are already included.
  float nowSurplus =
      std::min(in.evPower - in.battery - in.grid, in.pv);
  float nowHouse = std::max<int32_t>(in.load - in.evPower, 0);
  const float k = haveAverage ? EVSE_AVERAGE_WEIGHT : 1.0f;
  surplus += k * (nowSurplus - surplus);
  house += k * (nowHouse - house);
  grid += k * (in.grid - grid);
  haveAverage = true;

  float available = surplus;
  bool gridLimited = false;
  if (local) {
    available = EVSE_INVERTER_USABLE_W - house;
    if (grid > EVSE_GRID_TOLERANCE_W && in.evPower - grid < available) {
      available = in.evPower - grid;
      gridLimited = true;
    }
    if (in.soc <= minSoc)
      socBlocked = true;
    else if (in.soc >= std::min(minSoc + EVSE_SOC_HYSTERESIS, 100))
      socBlocked = false;
  }
  if (capped && in.nowMs - cappedAt >= EVSE_GRID_CAP_MS)
    capped = false;

  int32_t target = (int32_t)available / 100 * 100;
  if (capped)
    target = std::min(target, cap);
  target = std::max<int32_t>(target, EVSE_MIN_POWER_W);
  target = std::min<int32_t>(target, maxPower);

  if (!on) {
    if (socBlocked) {
      status = "Stopped: house battery low";
      startTimer.running = false;
      return NO_WRITE;
    }
    bool enough = available >= EVSE_START_POWER_W;
    status = enough  ? "Starting soon"
             : local ? "Stopped: not enough local power"
                     : "Stopped: not enough sun";
    if (startTimer.held(enough, in.nowMs, startDelay) &&
        writeAllowed(in.nowMs, EVSE_DECREASE_GAP_MS)) {
      startTimer.running = lowTimer.running = false;
      return write(target, in.nowMs);
    }
    return NO_WRITE;
  }

  if (socBlocked) {
    status = "Stopping: house battery low";
    return stop(in, EVSE_RESTART_DELAY_MS);
  }
  if (lowTimer.held(available < EVSE_STOP_POWER_W, in.nowMs,
                    EVSE_STOP_DELAY_MS)) {
    status = local ? "Stopping: not enough local power"
                   : "Stopping: not enough sun";
    return stop(in, gridLimited ? EVSE_GRID_RESTART_DELAY_MS
                                : EVSE_RESTART_DELAY_MS);
  }

  if (in.limit > maxPower && writeAllowed(in.nowMs, EVSE_DECREASE_GAP_MS))
    return write(target, in.nowMs);

  // No car drawing power: following the sun would only wear out the charger's
  // memory. The limit is corrected as soon as charging starts.
  if (in.state != EVSE_STATE_CHARGING) {
    status = "Ready, car not charging";
    return NO_WRITE;
  }

  status = local ? "Charging from sun and battery" : "Charging from the sun";
  // The car takes some 10 % less than the limit, so compare its real power
  if (available < in.evPower - EVSE_DEFICIT_TOLERANCE_W &&
      target < in.limit && writeAllowed(in.nowMs, EVSE_DECREASE_GAP_MS)) {
    if (gridLimited) {
      capped = true;
      cap = target;
      cappedAt = in.nowMs;
    }
    return write(target, in.nowMs);
  }
  // Raise only if the car really uses the present limit
  bool worthIt = target >= in.limit + EVSE_INCREASE_STEP_W ||
                 (target == maxPower && target > in.limit);
  if (worthIt && in.evPower * 4 >= in.limit * 3 &&
      writeAllowed(in.nowMs, EVSE_INCREASE_GAP_MS))
    return write(target, in.nowMs);
  return NO_WRITE;
}
