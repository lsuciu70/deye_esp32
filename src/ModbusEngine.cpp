#include "ModbusEngine.h"
#include "config.h"
#include "config_modbus.h"
#include <ModbusMaster.h>

ModbusMaster InverterNode;
static bool dumpDone = false;

void preTransmission() { digitalWrite(MODBUS_RTS_PIN, HIGH); }
void postTransmission() { digitalWrite(MODBUS_RTS_PIN, LOW); }

void ModbusEngine::begin() {
  pinMode(MODBUS_RTS_PIN, OUTPUT);
  digitalWrite(MODBUS_RTS_PIN, LOW);

  Serial1.begin(9600, SERIAL_8N1, MODBUS_RX_PIN, MODBUS_TX_PIN);
  InverterNode.begin(DEYE_SLAVE_ID, Serial1);
  InverterNode.preTransmission(preTransmission);
  InverterNode.postTransmission(postTransmission);
}

uint16_t ModbusEngine::parseRule1Unsigned(uint16_t raw) { return raw; }
int16_t ModbusEngine::parseRule2Signed(uint16_t raw) { return (int16_t)raw; }
uint32_t ModbusEngine::parseYamlRule3U32(uint16_t l, uint16_t h) {
  return ((uint32_t)h << 16) | l;
}
float ModbusEngine::parseYamlTemperature(uint16_t raw) {
  return ((float)raw - 1000.0f) * 0.1f;
}

bool ModbusEngine::poll(InverterData &data) {
  bool success = true;

  if (InverterNode.readHoldingRegisters(BA_START, BA_COUNT) ==
      InverterNode.ku8MBSuccess) {

    if (!dumpDone) {
      Logger::logPrintln("=== BA REGISTER DUMP (514-537) ===");
      for (uint16_t i = 0; i < BA_COUNT; i++) {
        String line = "REG " + String(BA_START + i) + " = " +
                      String(InverterNode.getResponseBuffer(i));
        Logger::logPrintln(line);
      }
      Logger::logPrintln("=================================");
      dumpDone = true;
    }

    data.dailyBatCharge =
        InverterNode.getResponseBuffer(OFF_DAILY_BAT_CHARGE) * 0.1f;
    data.dailyBatDischarge =
        InverterNode.getResponseBuffer(OFF_DAILY_BAT_DISCHARGE) * 0.1f;
    data.dailyEnergyBought =
        InverterNode.getResponseBuffer(OFF_DAILY_ENERGY_BOUGHT) * 0.1f;
    data.dailyEnergySold =
        InverterNode.getResponseBuffer(OFF_DAILY_ENERGY_SOLD) * 0.1f;
    data.dailyLoadCons =
        InverterNode.getResponseBuffer(OFF_DAILY_LOAD_CONS) * 0.1f;
    data.dailyProduction =
        InverterNode.getResponseBuffer(OFF_DAILY_PRODUCTION) * 0.1f;
    data.totalBatCharge =
        parseYamlRule3U32(
            InverterNode.getResponseBuffer(OFF_TOTAL_BAT_CHARGE),
            InverterNode.getResponseBuffer(OFF_TOTAL_BAT_CHARGE + 1)) *
        0.1f;
    data.totalBatDischarge =
        parseYamlRule3U32(
            InverterNode.getResponseBuffer(OFF_TOTAL_BAT_DISCHARGE),
            InverterNode.getResponseBuffer(OFF_TOTAL_BAT_DISCHARGE + 1)) *
        0.1f;
    data.totalEnergyBought =
        parseYamlRule3U32(
            InverterNode.getResponseBuffer(OFF_TOTAL_ENERGY_BOUGHT),
            InverterNode.getResponseBuffer(OFF_TOTAL_ENERGY_BOUGHT + 1)) *
        0.1f;
    data.totalEnergySold =
        parseYamlRule3U32(
            InverterNode.getResponseBuffer(OFF_TOTAL_ENERGY_SOLD),
            InverterNode.getResponseBuffer(OFF_TOTAL_ENERGY_SOLD + 1)) *
        0.1f;
    data.totalLoadCons =
        parseYamlRule3U32(
            InverterNode.getResponseBuffer(OFF_TOTAL_LOAD_CONS),
            InverterNode.getResponseBuffer(OFF_TOTAL_LOAD_CONS + 1)) *
        0.1f;
    data.totalProduction =
        parseYamlRule3U32(
            InverterNode.getResponseBuffer(OFF_TOTAL_PRODUCTION),
            InverterNode.getResponseBuffer(OFF_TOTAL_PRODUCTION + 1)) *
        0.1f;
    data.totalGridProd =
        parseYamlRule3U32(
            InverterNode.getResponseBuffer(OFF_TOTAL_GRID_PROD),
            InverterNode.getResponseBuffer(OFF_TOTAL_GRID_PROD + 1)) *
        0.1f;
  } else
    success = false;
  delay(20);

  return success;
}
