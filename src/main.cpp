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

void setup() {
  Serial.begin(115200);

  // Pornirea stivei de rețea și a porturilor hardware UART
  NetworkManager::begin();
  hardwareControl.begin();

  Logger::logPrintln("[SYSTEM] Deye Engine initialized cleanly.");
}

void loop() {
  // 1. Execuție asincronă pentru socket-uri rețea, Telnet și MQTT
  NetworkManager::loop();

  // 2. Secvențierea interogării Modbus RTU
  if (millis() - lastModbusPoll >= MODBUS_POLL_INTERVAL_MS) {
    lastModbusPoll = millis();

    bool success = hardwareControl.poll(sysData);

    if (success) {
      NetworkManager::publishState(sysData);
      Logger::logPrintln("[SUCCESS] Telemetry dispatched successfully.");
    } else {
      Logger::logPrintln("[ERROR] Modbus transaction failure chunk.");
    }
  }
}
