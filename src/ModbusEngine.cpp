#include "ModbusEngine.h"
#include "Logger.h"
#include "NetworkManager.h"
#include "SinglePhase.h"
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
  // Keep OTA / MQTT / Telnet responsive while waiting for Modbus replies
  InverterNode.idle(NetworkManager::service);
}

bool ModbusEngine::readBlock(uint8_t blockIndex, uint16_t start,
                             uint16_t count) {
  if (aborted) {
    failedBlocks++;
    return false;
  }
  if (blockIndex > 0)
    delay(20); // inter-frame gap between consecutive requests

  uint8_t result = InverterNode.readHoldingRegisters(start, count);
  lastResult = result;
  if (result == InverterNode.ku8MBSuccess) {
    seenMask |= (1u << blockIndex);
    return true;
  }

  failedBlocks++;
  if (result == InverterNode.ku8MBResponseTimedOut) {
    // Inverter not answering: skip the remaining blocks of this cycle
    aborted = true;
  }
  return false;
}

uint16_t ModbusEngine::parseRule1Unsigned(uint16_t raw) { return raw; }
int16_t ModbusEngine::parseRule2Signed(uint16_t raw) { return (int16_t)raw; }
uint32_t ModbusEngine::parseYamlRule3U32(uint16_t l, uint16_t h) {
  return ((uint32_t)h << 16) | l;
}
float ModbusEngine::parseYamlTemperature(uint16_t raw) {
  return ((float)raw - 1000.0f) * 0.1f;
}

// The inverter answered, but does not have these registers
static bool isRefusal(uint8_t result) {
  return result == InverterNode.ku8MBIllegalFunction ||
         result == InverterNode.ku8MBIllegalDataAddress ||
         result == InverterNode.ku8MBIllegalDataValue;
}

// Chooses the register map from the device type. Only the single-phase hybrids
// have their own; everything else is read as three-phase.
bool ModbusEngine::identify(InverterData &data) {
  uint8_t result = InverterNode.readHoldingRegisters(0, 1);
  // An inverter that answers but refuses register 0 is read as three-phase
  const bool refused = isRefusal(result);
  if (result != InverterNode.ku8MBSuccess && !refused)
    return false;
  const uint16_t type = refused ? 0 : InverterNode.getResponseBuffer(0);

  if (SinglePhase::isDeviceType(type)) {
    delay(20);
    // 16-17 rated power, 18 number of PV inputs
    if (InverterNode.readHoldingRegisters(16, 3) != InverterNode.ku8MBSuccess)
      return false;
    data.phases = 1;
    data.ratedPower = parseYamlRule3U32(InverterNode.getResponseBuffer(0),
                                        InverterNode.getResponseBuffer(1)) /
                      10;
    data.pvInputs = SinglePhase::pvInputs(InverterNode.getResponseBuffer(2));
    Logger::logPrintln("[SYSTEM] PV inputs register: 0x" +
                       String(InverterNode.getResponseBuffer(2), HEX));
    blocks = SinglePhase::BLOCK_COUNT;
  }
  data.deviceType = type;
  Logger::logPrintln("[SYSTEM] Inverter type 0x" + String(type, HEX) + ": " +
                     (data.phases == 1 ? "single-phase, " : "three-phase, ") +
                     String(data.pvInputs) + " PV inputs.");
  known = true;
  delay(20);
  return true;
}

uint8_t ModbusEngine::poll(InverterData &data) {
  failedBlocks = 0;
  aborted = false;
  if (!known && !identify(data))
    return blocks;

  if (data.phases == 1)
    pollSinglePhase(data);
  else
    pollThreePhase(data);

  data.modbusFailedBlocks = failedBlocks;
  return failedBlocks;
}

void ModbusEngine::pollSinglePhase(InverterData &data) {
  uint16_t regs[SinglePhase::MAX_BLOCK_REGISTERS];
  for (uint8_t b = 0; b < SinglePhase::BLOCK_COUNT; b++) {
    const SinglePhase::Block &block = SinglePhase::BLOCKS[b];
    if (!readBlock(b, block.start, block.count)) {
      // Models differ: a block this one does not have must not hold back the
      // others. Its values stay 0 and it counts as failed.
      if (!aborted && isRefusal(lastResult) && !(seenMask & (1u << b))) {
        seenMask |= 1u << b;
        Logger::logPrintln("[ERROR] The inverter refuses registers " +
                           String(block.start) + "-" +
                           String(block.start + block.count - 1) + ".");
      }
      continue;
    }
    for (uint8_t i = 0; i < block.count; i++)
      regs[i] = InverterNode.getResponseBuffer(i);
    SinglePhase::decode(b, regs, data);
  }
}

void ModbusEngine::pollThreePhase(InverterData &data) {
  if (readBlock(0, BA_START, BA_COUNT)) {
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
  }

  if (readBlock(1, B1_START, B1_COUNT)) {
    data.batTemp =
        parseYamlTemperature(InverterNode.getResponseBuffer(OFF_BAT_TEMPERATURE));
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
  }

  if (readBlock(2, B2A_START, B2A_COUNT)) {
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
    data.gridCurrL1 =
        parseRule2Signed(InverterNode.getResponseBuffer(OFF_GRID_CURRENT_L1)) *
        0.01f;
    data.gridCurrL2 =
        parseRule2Signed(InverterNode.getResponseBuffer(OFF_GRID_CURRENT_L2)) *
        0.01f;
    data.gridCurrL3 =
        parseRule2Signed(InverterNode.getResponseBuffer(OFF_GRID_CURRENT_L3)) *
        0.01f;
    data.extCtL1 =
        parseRule2Signed(InverterNode.getResponseBuffer(OFF_EXTERNAL_CT_L1));
    data.extCtL2 =
        parseRule2Signed(InverterNode.getResponseBuffer(OFF_EXTERNAL_CT_L2));
  }

  if (readBlock(3, B2B_START, B2B_COUNT)) {
    data.extCtL3 =
        parseRule2Signed(InverterNode.getResponseBuffer(OFF_EXTERNAL_CT_L3));
    data.totalGridPower =
        parseRule2Signed(InverterNode.getResponseBuffer(OFF_TOTAL_GRID_POWER));
  }

  if (readBlock(4, BD_START, BD_COUNT)) {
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
  }

  if (readBlock(5, BE_START, BE_COUNT)) {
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
  }

  if (readBlock(6, BF_START, BF_COUNT)) {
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
  }

  if (readBlock(7, BG_START, BG_COUNT)) {
    data.dcTemp = parseYamlTemperature(
        InverterNode.getResponseBuffer(OFF_DC_TEMPERATURE));
    data.acTemp = parseYamlTemperature(
        InverterNode.getResponseBuffer(OFF_AC_TEMPERATURE));
  }

  if (readBlock(8, BH_START, BH_COUNT)) {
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
  }
}
