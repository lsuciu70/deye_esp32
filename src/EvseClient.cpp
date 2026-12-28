#include "EvseClient.h"
#include "EvseProtocol.h"
#include "Logger.h"
#include <ArduinoJson.h>
#include <Preferences.h>
#include <WiFi.h>

static const char *PREFS_NAMESPACE = "evse";

// Shared between the main loop and the task, guarded by the mutex
static SemaphoreHandle_t mutex = nullptr;
static struct {
  uint32_t ip = 0; // 0 = disabled
  uint32_t loggerSerial = 0;
  uint32_t generation = 0; // changes with the settings: drops late replies
  bool hasData = false;
  EvseData data;
  unsigned long dataMs = 0;
  uint32_t readings = 0;
  const char *error = nullptr; // of the last attempt, nullptr = it worked
} shared;

static TaskHandle_t task = nullptr;

// Main loop only
static uint32_t seenReadings = 0;
static bool wasOnline = false;

namespace {
struct Lock {
  Lock() { xSemaphoreTake(mutex, portMAX_DELAY); }
  ~Lock() { xSemaphoreGive(mutex); }
};
} // namespace

// Waits until want bytes are in buf. False on timeout or a closed connection.
static bool receive(WiFiClient &client, uint8_t *buf, size_t &have, size_t want,
                    unsigned long startMs) {
  while (have < want) {
    int n = client.available();
    if (n > 0) {
      n = client.read(buf + have, want - have);
      if (n > 0)
        have += n;
      continue;
    }
    if (!client.connected() || millis() - startMs >= EVSE_REPLY_TIMEOUT_MS)
      return false;
    vTaskDelay(pdMS_TO_TICKS(10));
  }
  return true;
}

// One connection per reading. Returns nullptr on success, else the reason.
static const char *readCharger(uint32_t ip, uint32_t serial, EvseData &data) {
  static uint16_t seq = 0;
  static uint8_t frame[EvseProtocol::MAX_FRAME];
  static uint16_t regs[EVSE_REG_COUNT];

  WiFiClient client;
  if (!client.connect(IPAddress(ip), EVSE_PORT, EVSE_CONNECT_TIMEOUT_MS))
    return "cannot connect";

  seq++;
  EvseProtocol::buildRead(frame, serial, seq, EVSE_REG_START, EVSE_REG_COUNT);
  const char *error = nullptr;
  if (client.write(frame, EvseProtocol::READ_REQUEST_LEN) !=
      EvseProtocol::READ_REQUEST_LEN) {
    error = "send failed";
  } else {
    unsigned long start = millis();
    size_t have = 0, len = 0;
    if (!receive(client, frame, have, 3, start))
      error = "no reply";
    else if (!(len = EvseProtocol::frameLength(frame)))
      error = "invalid reply";
    else if (!receive(client, frame, have, len, start))
      error = "incomplete reply";
    else if (!EvseProtocol::parseRead(frame, len, serial, seq, regs,
                                      EVSE_REG_COUNT))
      error = "invalid reply";
  }
  client.stop();
  if (!error)
    data = EvseProtocol::decode(regs);
  return error;
}

static void taskLoop(void *) {
  for (;;) {
    uint32_t ip, serial, generation;
    {
      Lock lock;
      ip = shared.ip;
      serial = shared.loggerSerial;
      generation = shared.generation;
    }
    if (!ip) { // disabled: sleep until the settings change
      ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
      continue;
    }
    if (WiFi.status() == WL_CONNECTED) {
      EvseData data;
      const char *error = readCharger(ip, serial, data);
      Lock lock;
      if (generation == shared.generation) {
        shared.error = error;
        if (!error) {
          shared.data = data;
          shared.dataMs = millis();
          shared.hasData = true;
          shared.readings++;
        }
      }
    }
    // New settings end the wait early
    ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(EVSE_POLL_INTERVAL_MS));
  }
}

// Starts the task on the first use, so boards without a charger never run it
static void apply(const String &host, uint32_t loggerSerial) {
  IPAddress ip;
  bool on = host.length() && ip.fromString(host);
  {
    Lock lock;
    shared.ip = on ? (uint32_t)ip : 0;
    shared.loggerSerial = loggerSerial;
    shared.generation++;
    shared.hasData = false;
    shared.error = nullptr;
    seenReadings = shared.readings;
  }
  wasOnline = false;
  if (task)
    xTaskNotifyGive(task);
  else if (on &&
           xTaskCreate(taskLoop, "evse", 4096, nullptr, 1, &task) != pdPASS) {
    task = nullptr;
    Logger::logPrintln("[EVSE] Cannot start the task, out of memory.");
  }
  Logger::logPrintln(on ? "[EVSE] Charger at " + host + ", read-only."
                        : String("[EVSE] No charger configured."));
}

void EvseClient::begin() {
  mutex = xSemaphoreCreateMutex();
  Preferences p;
  p.begin(PREFS_NAMESPACE, false); // read-write so a fresh board creates it
  String host = p.isKey("host") ? p.getString("host") : String();
  uint32_t serial = p.getUInt("serial", 0);
  p.end();
  apply(host, serial);
}

bool EvseClient::loop() {
  bool nowOnline = online();
  if (nowOnline != wasOnline) {
    wasOnline = nowOnline;
    Logger::logPrintln(nowOnline ? String("[EVSE] Charger online.")
                                 : "[EVSE] Charger offline: " + status());
  }
  Lock lock;
  if (shared.readings == seenReadings)
    return false;
  seenReadings = shared.readings;
  return true;
}

bool EvseClient::enabled() {
  Lock lock;
  return shared.ip != 0;
}

bool EvseClient::online() {
  Lock lock;
  return shared.ip && shared.hasData &&
         millis() - shared.dataMs < EVSE_OFFLINE_AFTER_MS;
}

bool EvseClient::lastData(EvseData &data, unsigned long &ageMs) {
  Lock lock;
  if (!shared.hasData)
    return false;
  data = shared.data;
  ageMs = millis() - shared.dataMs;
  return true;
}

String EvseClient::lastDataJson() {
  EvseData e;
  unsigned long age;
  if (!lastData(e, age))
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
  String out;
  serializeJson(doc, out);
  return out;
}

String EvseClient::status() {
  Lock lock;
  if (!shared.ip)
    return "disabled";
  if (shared.error)
    return shared.error;
  if (WiFi.status() != WL_CONNECTED)
    return "no WiFi connection";
  return shared.hasData ? "online" : "connecting";
}

EvseSettings EvseClient::settings() {
  Lock lock;
  return {shared.ip ? IPAddress(shared.ip).toString() : String(),
          shared.loggerSerial};
}

void EvseClient::setSettings(const String &host, uint32_t loggerSerial) {
  Preferences p;
  p.begin(PREFS_NAMESPACE, false);
  p.putString("host", host);
  p.putUInt("serial", loggerSerial);
  p.end();
  apply(host, loggerSerial);
}
