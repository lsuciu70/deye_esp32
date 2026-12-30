// PC test, no board needed: see "Tests" in README.md
// Closed loop: a simple house, inverter and car around the real controller.
#include "EvseController.h"
#include <algorithm>
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <functional>

struct Sim {
  EvseController c;
  uint32_t now = 0xFFFFFFFF - 600000; // millis() wraps around during the test
  int limit = 0, writes = 0;
  bool plugged = true, inverterOk = true;
  double ev = 0, pv = 0, house = 500, soc = 60, batMax = 12000;
  double battery = 0, grid = 0;
  double evWh = 0, batWh = 0, gridWh = 0; // while the car is charging
  int seconds = 0;

  Sim(EvseProfile p, int maxW = 11000, int minSoc = 30) {
    c.configure(maxW, minSoc);
    c.choose(p);
  }
  void second() {
    double want = plugged && limit ? std::min(std::max(limit, 4200) * 0.92, 11000.0) : 0;
    ev += std::max(-3000.0, std::min(1000.0, want - ev)); // ramp
    double need = house + ev - pv * 0.97;
    // The battery covers what it can, the grid the rest; surplus charges the
    // battery first, then is sold
    battery = need > 0 ? std::min(need, soc > 10 ? batMax : 0)
                       : -std::min(-need, soc < 100 ? 10000.0 : 0);
    grid = need - battery;
    soc -= battery / 3600 / 32000 * 100;
    if (ev > 0) {
      evWh += ev / 3600;
      batWh += std::max(battery, 0.0) / 3600;
      gridWh += std::max(grid, 0.0) / 3600;
    }
    if (seconds++ % 5 == 0) {
      int w = c.step({now, (uint16_t)limit,
                      (uint16_t)(!limit ? EVSE_STATE_PAUSED
                                 : ev > 0 ? EVSE_STATE_CHARGING
                                          : EVSE_STATE_WAITING),
                      (int)ev, inverterOk, (int)pv, (int)battery, (int)grid,
                      (int)(house + ev), (int)soc});
      if (w >= 0) {
        assert(w == 0 || (w >= EVSE_MIN_POWER_W && w <= 22000));
        limit = w;
        writes++;
      }
    }
    now += 1000;
  }
  void run(int s, std::function<void(int)> f = nullptr) {
    for (int i = 0; i < s; i++) {
      if (f)
        f(i);
      second();
    }
  }
};

int main() {
  setbuf(stdout, nullptr);
  { // Free: one write, later changes elsewhere are left alone
    Sim s(EvseProfile::Free);
    s.run(600);
    assert(s.limit == 11000 && s.writes == 1);
    s.limit = 6000;
    s.run(600);
    assert(s.limit == 6000 && s.writes == 1);
    s.c.configure(8000, 30);
    s.run(600);
    assert(s.limit == 8000 && s.writes == 2);
    // Restored after a restart: no write
    s.c.restore(EvseProfile::Free, false, false);
    s.limit = 5000;
    s.run(600);
    assert(s.limit == 5000);
  }
  for (int soc : {15, 60, 99}) { // Solar: the battery level does not matter
    Sim s(EvseProfile::Solar);
    s.soc = soc;
    s.pv = 8000;
    s.run(3600);
    assert(s.limit > 6500 && s.limit < 8000);
    assert(s.batWh < 5 && s.gridWh < 5);
    // Too little sun: stops within 90 s and stays off
    s.pv = 3000;
    s.run(90);
    assert(s.limit == 0);
    int w = s.writes;
    s.run(3600);
    assert(s.writes == w);
  }
  { // Solar at night with a charger left at 11 kW: lowered, then stopped
    Sim s(EvseProfile::Solar);
    s.limit = 11000;
    s.run(60);
    assert(s.limit == 0 && s.writes <= 2);
  }
  { // Solar, a whole clear day and a cloudy one
    for (bool clouds : {false, true}) {
      Sim s(EvseProfile::Solar);
      s.run(12 * 3600, [&](int t) {
        double sun = 9500 * sin(M_PI * t / (12 * 3600.0));
        bool cloud = clouds && (t / 60) % 23 < 6;
        s.pv = sun * (cloud ? 0.35 : 1);
        s.house = (t / 60) % 47 < 4 ? 2500 : 500; // kettle, oven
      });
      printf("%s day: car %.1f kWh, from battery %.2f, from grid %.2f, "
             "%d writes\n",
             clouds ? "cloudy" : "clear ", s.evWh / 1000, s.batWh / 1000,
             s.gridWh / 1000, s.writes);
      assert(s.evWh > 15000 && s.batWh + s.gridWh < s.evWh * 0.05);
      assert(s.writes < 150);
    }
  }
  { // Solar with no car: the limit does not follow the sun
    Sim s(EvseProfile::Solar);
    s.plugged = false;
    s.run(8 * 3600, [&](int t) { s.pv = 6500 + 1500 * sin(t / 600.0); });
    assert(s.writes == 1 && s.limit > 0);
  }
  { // Local at night: from the battery, down to its threshold, no grid
    Sim s(EvseProfile::Local);
    s.run(4000); // the house alone would go on draining it afterwards
    printf("local night: car %.1f kWh, from grid %.2f, battery at %.0f %%, "
           "%d writes\n",
           s.evWh / 1000, s.gridWh / 1000, s.soc, s.writes);
    assert(s.limit == 0 && s.soc > 28 && s.soc < 31 && s.gridWh < 5);
    int w = s.writes;
    s.soc = 33; // between the threshold and the resume point
    s.run(1800);
    assert(s.writes == w);
    s.soc = 45;
    s.run(400);
    assert(s.limit > 0);
  }
  { // Local with a weak battery: backs off until the grid is not used
    Sim s(EvseProfile::Local);
    s.batMax = 7000;
    s.run(1800);
    printf("local weak battery: limit %d W, from grid %.2f of %.1f kWh, "
           "%d writes\n",
           s.limit, s.gridWh / 1000, s.evWh / 1000, s.writes);
    assert(s.limit > 4200 && s.limit < 7500 && s.gridWh < s.evWh * 0.1);
  }
  { // Local when the inverter does not discharge at all: must not flap
    Sim s(EvseProfile::Local);
    s.batMax = 0;
    s.run(4 * 3600);
    assert(s.writes == 0);
  }
  for (EvseProfile p : {EvseProfile::Solar, EvseProfile::Local}) {
    Sim s(p); // No inverter data: stop, then resume by itself
    s.pv = 9000;
    s.run(300);
    assert(s.limit > 0);
    s.inverterOk = false;
    s.run(60);
    assert(s.limit == 0);
    s.inverterOk = true;
    s.run(400);
    assert(s.limit > 0);
  }
  for (EvseProfile p : {EvseProfile::Solar, EvseProfile::Local}) {
    Sim s(p); // The car stops: back to Free at the maximum, even if the sun
              // goes away meanwhile
    s.pv = 7000;
    s.run(1200);
    assert(s.limit > 0 && s.c.currentProfile() == p && s.c.hasCharged());
    s.plugged = false;
    s.pv = 0;
    s.run(240);
    assert(s.c.currentProfile() == p);
    s.run(120);
    assert(s.c.currentProfile() == EvseProfile::Free && s.limit == 11000);
    int w = s.writes;
    s.plugged = true; // the next session is at the maximum
    s.run(600);
    assert(s.writes == w && s.ev > 9000);
  }
  { // Chosen before plugging in: waits for the car
    Sim s(EvseProfile::Solar);
    s.pv = 8000;
    s.plugged = false;
    s.run(3 * 3600);
    assert(s.c.currentProfile() == EvseProfile::Solar);
    s.plugged = true;
    s.run(600);
    assert(s.c.hasCharged());
    // A night without sun is our pause, not the end
    s.pv = 0;
    s.run(12 * 3600);
    assert(s.c.currentProfile() == EvseProfile::Solar && s.limit == 0);
    s.pv = 8000;
    s.run(600);
    assert(s.limit > 0);
    // A short break of the car is not the end either
    s.plugged = false;
    s.run(120);
    s.plugged = true;
    s.run(600);
    assert(s.c.currentProfile() == EvseProfile::Solar);
    // Restart after the car finished: the session still ends
    s.plugged = false;
    s.run(60);
    s.c.restore(EvseProfile::Solar, false, true);
    s.run(400);
    assert(s.c.currentProfile() == EvseProfile::Free && s.limit == 11000);
  }
  { // Stop, plug in, pick Local: never charges at the maximum in between
    Sim s(EvseProfile::Free);
    s.plugged = false;
    s.run(60);
    s.c.choose(EvseProfile::Stop);
    s.run(6);
    assert(s.limit == 0);
    s.plugged = true;
    s.run(1200);
    assert(s.evWh == 0 && s.writes == 2);
    puts(s.c.statusText());
    s.c.choose(EvseProfile::Local);
    s.run(120);
    assert(s.limit > 0 && s.ev > 0 &&
           s.c.currentProfile() == EvseProfile::Local);
  }
  { // Stop while charging, then forgotten: Free after the set time
    Sim s(EvseProfile::Free);
    s.c.configure(11000, 30, 10);
    s.run(300);
    s.c.choose(EvseProfile::Stop);
    s.run(590);
    assert(s.limit == 0 && s.c.currentProfile() == EvseProfile::Stop);
    s.run(30);
    assert(s.limit == 11000 && s.c.currentProfile() == EvseProfile::Free);
    // Chosen again: the time starts over. Restart: the same, without a write
    s.c.choose(EvseProfile::Stop);
    s.run(400);
    s.c.choose(EvseProfile::Stop);
    s.run(400);
    s.c.restore(EvseProfile::Stop, s.c.isLimitPending(), false);
    int w = s.writes;
    s.run(400);
    assert(s.c.currentProfile() == EvseProfile::Stop && s.writes == w);
    s.run(300);
    assert(s.c.currentProfile() == EvseProfile::Free && s.limit == 11000);
  }
  { // A lower maximum applies while charging
    Sim s(EvseProfile::Local);
    s.run(300);
    assert(s.limit == 11000);
    s.c.configure(6000, 30);
    s.run(60);
    assert(s.limit == 6000);
  }
  puts("EVSE controller tests passed");
}
