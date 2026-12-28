#include "EvseManager.h"
#include "InverterData.h"
#include "Logger.h"
#include "ModbusEngine.h"
#include "NetworkManager.h"
#include "config.h"
#include "config_modbus.h"
#include <Arduino.h>

// Obiectele sistemului - Alocate static în mod complet sigur
InverterData sysData;
ModbusEngine hardwareControl;

unsigned long lastModbusPoll = 0;
unsigned long lastModbusOkMs = 0;

// Mark sensors unavailable after this long with every Modbus block failing
constexpr unsigned long MODBUS_OFFLINE_AFTER_MS = 30UL * 1000UL;

void setup() {
  Serial.begin(115200);

  // Pornirea stivei de rețea și a porturilor hardware UART
  NetworkManager::begin();
  hardwareControl.begin();
  EvseManager::begin();

  Logger::logPrintln("[SYSTEM] Deye Engine initialized cleanly.");
}

void loop() {
  // 1. Execuție asincronă pentru socket-uri rețea, Telnet și MQTT
  NetworkManager::loop();
  if (EvseManager::loop())
    NetworkManager::publishEvseState();

  // 2. Secvențierea interogării Modbus RTU
  if (millis() - lastModbusPoll >= MODBUS_POLL_INTERVAL_MS) {
    lastModbusPoll = millis();

    uint8_t failed = hardwareControl.poll(sysData);
    bool anyOk = failed < ModbusEngine::BLOCK_COUNT;
    if (failed == 0)
      EvseManager::addInverterSample(sysData);

    if (anyOk)
      lastModbusOkMs = millis();
    if (failed > 0)
      Logger::logPrintln("[ERROR] Modbus: " + String(failed) + "/" +
                         String(ModbusEngine::BLOCK_COUNT) +
                         " blocks failed this cycle.");

    // Publish only once every block has real data (no boot-time zeros);
    // failed blocks keep their last good values.
    if (anyOk && hardwareControl.allBlocksSeen()) {
      NetworkManager::setInverterOnline(true);
      NetworkManager::publishState(sysData);
    } else if (millis() - lastModbusOkMs >= MODBUS_OFFLINE_AFTER_MS) {
      NetworkManager::setInverterOnline(false);
    }
  }
}
