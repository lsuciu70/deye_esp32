#pragma once
#include "InverterData.h"

class ModbusEngine {
public:
  void begin();
  static constexpr uint8_t BLOCK_COUNT = 9;

  // Reads all blocks; returns how many failed this cycle. Fields of a failed
  // block keep their last good value.
  uint8_t poll(InverterData &data);
  // True once every block has been read successfully at least once since boot
  bool allBlocksSeen() const { return seenMask == (1u << BLOCK_COUNT) - 1; }

private:
  bool readBlock(uint8_t blockIndex, uint16_t start, uint16_t count);

  uint16_t seenMask = 0;
  uint8_t failedBlocks = 0;
  bool aborted = false;

  static uint16_t parseRule1Unsigned(uint16_t rawValue);
  static int16_t parseRule2Signed(uint16_t rawValue);
  static uint32_t parseYamlRule3U32(uint16_t lowWord, uint16_t highWord);
  static float parseYamlTemperature(uint16_t rawValue);
};
