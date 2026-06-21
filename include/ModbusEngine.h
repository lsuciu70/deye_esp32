#pragma once
#include "InverterData.h"

class ModbusEngine {
public:
  void begin();
  bool poll(InverterData &data);

private:
  static uint16_t parseRule1Unsigned(uint16_t rawValue);
  static int16_t parseRule2Signed(uint16_t rawValue);
  static uint32_t parseYamlRule3U32(uint16_t lowWord, uint16_t highWord);
  static float parseYamlTemperature(uint16_t rawValue);
};
