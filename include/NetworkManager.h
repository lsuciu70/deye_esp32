#pragma once
#include "InverterData.h"

class NetworkManager {
public:
  static void begin();
  static void loop();
  static void publishState(const InverterData &data);
  static void writeTelnet(const String &text);

private:
  static void publishDiscoveryConfigs();
  static void
  sendHomeAssistantDiscovery(const String &sensor_name, const String &uniq_id,
                             const String &unit, const String &device_class,
                             const String &state_key, const String &state_class,
                             int precision);
};
