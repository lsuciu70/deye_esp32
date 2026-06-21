#include "ModbusEngine.h"
#include "config.h"
#include "config_modbus.h"
#include <ModbusMaster.h>

ModbusMaster InverterNode;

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

  if (InverterNode.readHoldingRegisters(B1_START, B1_COUNT) ==
      InverterNode.ku8MBSuccess) {
    data.batTemp =
        (float)((int16_t)InverterNode.getResponseBuffer(OFF_BAT_TEMPERATURE)) *
        0.1f;
    data.batVolt =
        parseRule1Unsigned(InverterNode.getResponseBuffer(OFF_BAT_VOLTAGE)) *
        0.01f;
    data.batSoc =
        parseRule1Unsigned(InverterNode.getResponseBuffer(OFF_BAT_SOC));
    data.batPower =
        parseRule2Signed(InverterNode.getResponseBuffer(OFF_BAT_POWER));
    data.batCurr =
        parseRule2Signed(InverterNode.getResponseBuffer(OFF_BAT_CURRENT)) *
        0.01f;
  } else
    success = false;
  delay(20);

  if (InverterNode.readHoldingRegisters(B2A_START, B2A_COUNT) ==
      InverterNode.ku8MBSuccess) {
    data.gridVoltL1 = parseRule1Unsigned(
                          InverterNode.getResponseBuffer(OFF_GRID_VOLTAGE_L1)) *
                      0.1f;
    data.gridVoltL2 = parseRule1Unsigned(
                          InverterNode.getResponseBuffer(OFF_GRID_VOLTAGE_L2)) *
                      0.1f;
    data.gridVoltL3 = parseRule1Unsigned(
                          InverterNode.getResponseBuffer(OFF_GRID_VOLTAGE_L3)) *
                      0.1f;
    data.intCtL1 =
        parseRule2Signed(InverterNode.getResponseBuffer(OFF_INTERNAL_CT_L1));
    data.intCtL2 =
        parseRule2Signed(InverterNode.getResponseBuffer(OFF_INTERNAL_CT_L2));
    data.intCtL3 =
        parseRule2Signed(InverterNode.getResponseBuffer(OFF_INTERNAL_CT_L3));
    data.currentL1 =
        parseRule2Signed(InverterNode.getResponseBuffer(OFF_GRID_CURRENT_L1)) *
        0.01f;
    data.currentL2 =
        parseRule2Signed(InverterNode.getResponseBuffer(OFF_GRID_CURRENT_L2)) *
        0.01f;
    data.currentL3 =
        parseRule2Signed(InverterNode.getResponseBuffer(OFF_GRID_CURRENT_L3)) *
        0.01f;
    data.extCtL1 =
        parseRule2Signed(InverterNode.getResponseBuffer(OFF_EXTERNAL_CT_L1));
    data.extCtL2 =
        parseRule2Signed(InverterNode.getResponseBuffer(OFF_EXTERNAL_CT_L2));
  } else
    success = false;
  delay(20);

  if (InverterNode.readHoldingRegisters(B2B_START, B2B_COUNT) ==
      InverterNode.ku8MBSuccess) {
    data.extCtL3 =
        parseRule2Signed(InverterNode.getResponseBuffer(OFF_EXTERNAL_CT_L3));
    data.totalGridPower =
        parseRule2Signed(InverterNode.getResponseBuffer(OFF_TOTAL_GRID_POWER));
    data.invL1Power =
        parseRule2Signed(InverterNode.getResponseBuffer(OFF_INVERTER_L1_POWER));
    data.invL2Power =
        parseRule2Signed(InverterNode.getResponseBuffer(OFF_INVERTER_L2_POWER));
    data.invL3Power =
        parseRule2Signed(InverterNode.getResponseBuffer(OFF_INVERTER_L3_POWER));
  } else
    success = false;
  delay(20);

  if (InverterNode.readHoldingRegisters(BD_START, BD_COUNT) ==
      InverterNode.ku8MBSuccess) {
    data.currentL1 =
        parseRule2Signed(InverterNode.getResponseBuffer(OFF_CURRENT_L1)) *
        0.01f;
    data.currentL2 =
        parseRule2Signed(InverterNode.getResponseBuffer(OFF_CURRENT_L2)) *
        0.01f;
    data.currentL3 =
        parseRule2Signed(InverterNode.getResponseBuffer(OFF_CURRENT_L3)) *
        0.01f;
    data.invL1Power = parseRule2Signed(
        InverterNode.getResponseBuffer(OFF_INVERTER_L1_POWER_D));
    data.invL2Power = parseRule2Signed(
        InverterNode.getResponseBuffer(OFF_INVERTER_L2_POWER_D));
    data.invL3Power = parseRule2Signed(
        InverterNode.getResponseBuffer(OFF_INVERTER_L3_POWER_D));
  } else
    success = false;
  delay(20);

  if (InverterNode.readHoldingRegisters(BE_START, BE_COUNT) ==
      InverterNode.ku8MBSuccess) {
    data.loadVoltL1 = parseRule1Unsigned(
                          InverterNode.getResponseBuffer(OFF_LOAD_VOLTAGE_L1)) *
                      0.1f;
    data.loadVoltL2 = parseRule1Unsigned(
                          InverterNode.getResponseBuffer(OFF_LOAD_VOLTAGE_L2)) *
                      0.1f;
    data.loadVoltL3 = parseRule1Unsigned(
                          InverterNode.getResponseBuffer(OFF_LOAD_VOLTAGE_L3)) *
                      0.1f;
    data.loadL1Power =
        parseRule1Unsigned(InverterNode.getResponseBuffer(OFF_LOAD_L1_POWER));
    data.loadL2Power =
        parseRule1Unsigned(InverterNode.getResponseBuffer(OFF_LOAD_L2_POWER));
    data.loadL3Power =
        parseRule1Unsigned(InverterNode.getResponseBuffer(OFF_LOAD_L3_POWER));
    data.totalLoadPower = parseRule1Unsigned(
        InverterNode.getResponseBuffer(OFF_TOTAL_LOAD_POWER));
  } else
    success = false;
  delay(20);

  if (InverterNode.readHoldingRegisters(BF_START, BF_COUNT) ==
      InverterNode.ku8MBSuccess) {
    data.pv1Power =
        parseRule1Unsigned(InverterNode.getResponseBuffer(OFF_PV1_POWER));
    data.pv2Power =
        parseRule1Unsigned(InverterNode.getResponseBuffer(OFF_PV2_POWER));
    data.pv1Volt =
        parseRule1Unsigned(InverterNode.getResponseBuffer(OFF_PV1_VOLTAGE)) *
        0.1f;
    data.pv2Volt =
        parseRule1Unsigned(InverterNode.getResponseBuffer(OFF_PV2_VOLTAGE)) *
        0.1f;
    data.pv1Curr =
        parseRule1Unsigned(InverterNode.getResponseBuffer(OFF_PV1_CURRENT)) *
        0.1f;
    data.pv2Curr =
        parseRule1Unsigned(InverterNode.getResponseBuffer(OFF_PV2_CURRENT)) *
        0.1f;
  } else
    success = false;
  delay(20);

  if (InverterNode.readHoldingRegisters(BG_START, BG_COUNT) ==
      InverterNode.ku8MBSuccess) {
    data.dcTemp = parseYamlTemperature(
        InverterNode.getResponseBuffer(OFF_DC_TEMPERATURE));
    data.acTemp = parseYamlTemperature(
        InverterNode.getResponseBuffer(OFF_AC_TEMPERATURE));
  } else
    success = false;
  delay(20);

  if (InverterNode.readHoldingRegisters(BH_START, BH_COUNT) ==
      InverterNode.ku8MBSuccess) {
    data.touSoc[0] =
        parseRule1Unsigned(InverterNode.getResponseBuffer(OFF_TOU_SOC_STAGE1));
    data.touSoc[1] =
        parseRule1Unsigned(InverterNode.getResponseBuffer(OFF_TOU_SOC_STAGE2));
    data.touSoc[2] =
        parseRule1Unsigned(InverterNode.getResponseBuffer(OFF_TOU_SOC_STAGE3));
    data.touSoc[3] =
        parseRule1Unsigned(InverterNode.getResponseBuffer(OFF_TOU_SOC_STAGE4));
    data.touSoc[4] =
        parseRule1Unsigned(InverterNode.getResponseBuffer(OFF_TOU_SOC_STAGE5));
    data.touSoc[5] =
        parseRule1Unsigned(InverterNode.getResponseBuffer(OFF_TOU_SOC_STAGE6));
    data.workModeRaw = parseRule1Unsigned(
        InverterNode.getResponseBuffer(OFF_ENERGY_WORK_MODE));
  } else
    success = false;

  return success;
}
