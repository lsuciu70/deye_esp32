#include "EvseClient.h"
#include "EvseProtocol.h"
#include "Logger.h"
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
  int32_t newLimit = -1;       // W to write, -1 = nothing
  uint32_t writes = 0;
  EvseLog log;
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

static uint16_t seq = 0;
static uint8_t frame[EvseProtocol::MAX_FRAME];

// Sends the request in frame and receives the reply into it, on a connection
// of its own. Returns nullptr on success, else the reason.
static const char *exchange(uint32_t ip, size_t requestLen, size_t &len) {
  WiFiClient client;
  if (!client.connect(IPAddress(ip), EVSE_PORT, EVSE_CONNECT_TIMEOUT_MS))
    return "cannot connect";

  const char *error = nullptr;
  if (client.write(frame, requestLen) != requestLen) {
    error = "send failed";
  } else {
    unsigned long start = millis();
    size_t have = 0;
    if (!receive(client, frame, have, 3, start))
      error = "no reply";
    else if (!(len = EvseProtocol::frameLength(frame)))
      error = "invalid reply";
    else if (!receive(client, frame, have, len, start))
      error = "incomplete reply";
  }
  client.stop();
  return error;
}

static uint16_t regs[EVSE_REG_COUNT]; // the last reading, task only

static const char *readCharger(uint32_t ip, uint32_t serial, EvseData &data) {
  size_t len = 0;
  const char *error =
      exchange(ip,
               EvseProtocol::buildRead(frame, serial, ++seq, EVSE_REG_START,
                                       EVSE_REG_COUNT),
               len);
  if (error)
    return error;
  if (!EvseProtocol::parseRead(frame, len, serial, seq, regs, EVSE_REG_COUNT))
    return "invalid reply";
  data = EvseProtocol::decode(regs);
  return nullptr;
}

static bool writeCharger(uint32_t ip, uint32_t serial, uint16_t limit) {
  size_t len = 0;
  return !exchange(ip,
                   EvseProtocol::buildWrite(frame, serial, ++seq,
                                            EVSE_REG_POWER_LIMIT, limit),
                   len) &&
         EvseProtocol::parseWrite(frame, len, serial, seq,
                                  EVSE_REG_POWER_LIMIT);
}

static void taskLoop(void *) {
  for (;;) {
    uint32_t ip, serial, generation;
    int32_t newLimit;
    {
      Lock lock;
      ip = shared.ip;
      serial = shared.loggerSerial;
      generation = shared.generation;
      newLimit = shared.newLimit;
      shared.newLimit = -1;
    }
    if (!ip) { // disabled: sleep until the settings change
      ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
      continue;
    }
    if (WiFi.status() == WL_CONNECTED) {
      if (newLimit >= 0 && writeCharger(ip, serial, newLimit)) {
        Lock lock;
        shared.writes++;
      }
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
          shared.log.add(regs, shared.dataMs);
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
    shared.log.clear();
    shared.newLimit = -1;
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
  Logger::logPrintln(on ? "[EVSE] Charger at " + host + "."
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

void EvseClient::writeLimit(uint16_t watts) {
  if (watts != 0 && (watts < EVSE_MIN_POWER_W || watts > EVSE_RATED_POWER_W))
    return;
  {
    Lock lock;
    if (!shared.ip)
      return;
    shared.newLimit = watts;
  }
  xTaskNotifyGive(task);
}

uint32_t EvseClient::writeCount() {
  Lock lock;
  return shared.writes;
}

void EvseClient::copyLog(EvseLog &out) {
  Lock lock;
  out = shared.log;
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
