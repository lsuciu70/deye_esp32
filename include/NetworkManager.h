#pragma once
#include "InverterData.h"
#include <Arduino.h>

struct MqttSettings {
  String host; // empty = MQTT disabled
  uint16_t port;
  String user;
  bool hasPassword;
  String baseTopic; // topics are <base>/state and <base>/availability
};

class NetworkManager {
public:
  static void begin();
  static void loop();
  static void publishState(const InverterData &data);
  // Call once, when the inverter has been identified: until then no sensors
  // are announced to Home Assistant.
  static void setInverterInfo(const InverterData &data);
  static uint8_t phases();
  static uint8_t pvInputs();
  // EV charger: state on <base>/evse/state, profile
  // chosen on <base>/evse/profile/set. The discovery call removes the
  // sensors from Home Assistant when no charger is configured.
  static void publishEvseState();
  static void publishEvseDiscovery();
  static void writeTelnet(const String &text);
  // Lightweight servicing (OTA, MQTT keepalive, Telnet accept) that is safe to
  // call while blocked waiting on Modbus. Never (re)connects MQTT.
  static void service();
  // Publishes availability "online"/"offline" (retained) when it changes
  static void setInverterOnline(bool online);
  static bool isInverterOnline();
  // Last state JSON built by publishState ("" until the first one) and the
  // millis() when it was built. Served by the web dashboard.
  static const char *lastStateJson();
  static unsigned long lastStateMs();

  // Broker settings, persisted in NVS. setMqttSettings() applies them at
  // once: it marks the hub offline on the old broker, disconnects, and the
  // loop reconnects to the new one. password == nullptr keeps the saved one.
  static MqttSettings mqttSettings();
  static void setMqttSettings(const String &host, uint16_t port,
                              const String &user, const String *password,
                              const String &baseTopic);
  // Marks the hub offline, disconnects and deletes every MQTT setting from
  // NVS: back to defaults, MQTT disabled.
  static void resetMqttSettings();
  // "disabled", "connected" or "disconnected"
  static const char *mqttStatus();

private:
  static void publishDiscoveryConfigs();
  static void loadMqttSettings();
  static void publishAvailability();
  static void handleTelnetClient();
  static void
  sendHomeAssistantDiscovery(const String &sensor_name, const String &uniq_id,
                             const String &unit, const String &device_class,
                             const String &state_key, const String &state_class,
                             int precision, bool diagnostic = false);
};
