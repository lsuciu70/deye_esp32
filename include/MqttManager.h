#pragma once
#include "InverterData.h"
#include <PubSubClient.h>
#include <WiFi.h>

class MqttManager {
public:
  MqttManager();
  ~MqttManager();
  void begin();
  void loop();
  void publishState(const InverterData &data);

private:
  void publishDiscoveryConfigs();
  void sendHomeAssistantDiscovery(const String &sensor_name,
                                  const String &uniq_id, const String &unit,
                                  const String &device_class,
                                  const String &state_key,
                                  const String &state_class, int precision);

  WiFiClient *wifiClient;
  PubSubClient *mqttClient;
  unsigned long lastMqttCheck;
};
