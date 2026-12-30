#include "EvseManager.h"
#include "EvseClient.h"
#include "EvseProtocol.h"
#include "Logger.h"
#include <ArduinoJson.h>
#include <Preferences.h>

static const char *PREFS_NAMESPACE = "evse";
static const char *const NAMES[] = {"Free charging", "Solar only",
                                    "Local only", "Stop"};

static EvseController controller;
static uint16_t maxPowerW = EVSE_DEFAULT_MAX_POWER_W;
static uint8_t minSocPct = EVSE_DEFAULT_MIN_SOC;
static uint8_t stopMin = EVSE_DEFAULT_STOP_MIN;

// What is in NVS
static struct {
  EvseProfile profile;
  bool pending, charged;
} saved;
static bool changed = false;

// Inverter readings since the last charger reading, averaged
static struct {
  int32_t pv = 0, battery = 0, grid = 0, load = 0;
  int32_t count = 0;
} sum;
static EvseInput input = {};
static bool haveSample = false;
static unsigned long lastSampleMs = 0;

// Kept in NVS so that a restart continues the session: the profile, whether the
// limit of "Free charging" or "Stop" still has to be written, and whether the car has
// charged. Writes only what changed, a few times per session.
static void saveProgress() {
  const EvseProfile profile = controller.currentProfile();
  const bool pending = controller.isLimitPending();
  const bool charged = controller.hasCharged();
  if (profile == saved.profile && pending == saved.pending &&
      charged == saved.charged)
    return;
  saved = {profile, pending, charged};
  Preferences p;
  p.begin(PREFS_NAMESPACE, false);
  p.putUChar("profile", (uint8_t)profile);
  p.putBool("pending", pending);
  p.putBool("charged", charged);
  p.end();
}

void EvseManager::begin() {
  Preferences p;
  p.begin(PREFS_NAMESPACE, false); // read-write so a fresh board creates it
  uint8_t profile = p.getUChar("profile", 0);
  bool pending = p.getBool("pending", true); // true: first use
  bool charged = p.getBool("charged", false);
  maxPowerW = p.getUShort("max_power", EVSE_DEFAULT_MAX_POWER_W);
  minSocPct = p.getUChar("min_soc", EVSE_DEFAULT_MIN_SOC);
  stopMin = p.getUChar("stop_min", EVSE_DEFAULT_STOP_MIN);
  p.end();
  if (profile > (uint8_t)EvseProfile::Stop)
    profile = 0;
  saved = {(EvseProfile)profile, pending, charged};
  controller.configure(maxPowerW, minSocPct, stopMin);
  controller.restore((EvseProfile)profile, pending, charged);
  EvseClient::begin();
}

void EvseManager::addInverterSample(const InverterData &d) {
  sum.pv += d.pv1Power + d.pv2Power;
  sum.battery += d.batPower;
  sum.grid += d.totalGridPower;
  sum.load += d.totalLoadPower;
  sum.count++;
  input.soc = d.batSoc;
  haveSample = true;
  lastSampleMs = millis();
}

bool EvseManager::loop() {
  bool publish = changed;
  changed = false;
  if (!EvseClient::loop())
    return publish;

  EvseData e;
  unsigned long age;
  if (!EvseClient::lastData(e, age))
    return publish;
  if (sum.count) {
    input.pv = sum.pv / sum.count;
    input.battery = sum.battery / sum.count;
    input.grid = sum.grid / sum.count;
    input.load = sum.load / sum.count;
    sum = {};
  }
  // Just started: wait for the inverter instead of pausing a running session
  if (!haveSample && millis() < EVSE_INVERTER_STALE_MS)
    return true;
  input.nowMs = millis();
  input.inverterOk =
      haveSample && millis() - lastSampleMs < EVSE_INVERTER_STALE_MS;
  input.limit = e.powerLimit;
  input.state = e.state;
  input.evPower = e.power;

  const EvseProfile before = controller.currentProfile();
  int limit = controller.step(input);
  saveProgress();
  if (controller.currentProfile() != before)
    Logger::logPrintln(String(before == EvseProfile::Stop
                                  ? "[EVSE] Stop timed out, back to "
                                  : "[EVSE] Session over, back to ") +
                       String(profileName()) + ".");
  if (limit != EvseController::NO_WRITE) {
    Logger::logPrintln("[EVSE] " + String(profileName()) + ": limit " +
                       String(e.powerLimit) + " -> " + String(limit) + " W (" +
                       statusText() + ")");
    EvseClient::writeLimit(limit);
  }
  return true;
}

bool EvseManager::setProfile(const String &name) {
  for (uint8_t i = 0; i <= (uint8_t)EvseProfile::Stop; i++) {
    if (name != NAMES[i])
      continue;
    changed = true;
    if (controller.currentProfile() == (EvseProfile)i &&
        (EvseProfile)i != EvseProfile::Free &&
        (EvseProfile)i != EvseProfile::Stop) // again: its time starts over
      return true; // already running, keep its timers
    controller.choose((EvseProfile)i);
    saveProgress();
    Logger::logPrintln("[EVSE] Profile: " + name);
    return true;
  }
  return false;
}

const char *EvseManager::profileName() {
  return NAMES[(uint8_t)controller.currentProfile()];
}
const char *EvseManager::statusText() { return controller.statusText(); }
uint16_t EvseManager::maxPower() { return maxPowerW; }
uint8_t EvseManager::minSoc() { return minSocPct; }
uint8_t EvseManager::stopMinutes() { return stopMin; }

void EvseManager::setLimits(uint16_t power, uint8_t soc, uint8_t stop) {
  if (power == maxPowerW && soc == minSocPct && stop == stopMin)
    return;
  maxPowerW = power;
  minSocPct = soc;
  stopMin = stop;
  Preferences p;
  p.begin(PREFS_NAMESPACE, false);
  p.putUShort("max_power", power);
  p.putUChar("min_soc", soc);
  p.putUChar("stop_min", stop);
  p.end();
  controller.configure(power, soc, stop);
  saveProgress();
}

String EvseManager::stateJson() {
  EvseData e;
  unsigned long age;
  if (!EvseClient::lastData(e, age))
    return String();

  JsonDocument doc;
  doc["state"] = EvseProtocol::stateText(e.state);
  doc["state_raw"] = e.state;
  doc["stop_reason"] = e.stopReason;
  doc["power"] = e.power;
  doc["power_limit"] = e.powerLimit;
  doc["session_limit"] = e.sessionLimit;
  doc["energy_today"] = serialized(String(e.energyToday, 1));
  doc["energy_total"] = e.energyTotal;
  for (int i = 0; i < 3; i++) {
    String phase = "_l" + String(i + 1);
    doc["power" + phase] = e.phasePower[i];
    doc["current" + phase] = serialized(String(e.current[i], 1));
    doc["voltage" + phase] = serialized(String(e.inputVolt[i], 1));
  }
  doc["relay1_temperature"] = e.relayTemp[0];
  doc["relay2_temperature"] = e.relayTemp[1];
  doc["profile"] = profileName();
  doc["profile_status"] = statusText();
  doc["limit_writes"] = EvseClient::writeCount();
  String out;
  serializeJson(doc, out);
  return out;
}
