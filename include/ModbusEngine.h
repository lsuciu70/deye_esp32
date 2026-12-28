#pragma once
#include "InverterData.h"
#include <Arduino.h>

class ModbusEngine {
public:
  void begin();
  // How many blocks a cycle has; depends on the inverter
  uint8_t blockCount() const { return blocks; }
  // False until the inverter has answered what it is
  bool identified() const { return known; }

  // Reads all blocks; returns how many failed this cycle. Fields of a failed
  // block keep their last good value.
  uint8_t poll(InverterData &data);
  // True once every block has been read successfully at least once since boot
  bool allBlocksSeen() const { return known && seenMask == (1u << blocks) - 1; }

private:
  static constexpr uint8_t THREE_PHASE_BLOCKS = 9;

  bool identify(InverterData &data);
  void pollThreePhase(InverterData &data);
  void pollSinglePhase(InverterData &data);
  bool readBlock(uint8_t blockIndex, uint16_t start, uint16_t count);

  bool known = false;
  uint8_t blocks = THREE_PHASE_BLOCKS;
  uint16_t seenMask = 0;
  uint8_t lastResult = 0; // of the last block read
  uint8_t failedBlocks = 0;
  bool aborted = false;

  static uint16_t parseRule1Unsigned(uint16_t rawValue);
  static int16_t parseRule2Signed(uint16_t rawValue);
  static uint32_t parseYamlRule3U32(uint16_t lowWord, uint16_t highWord);
  static float parseYamlTemperature(uint16_t rawValue);
};
