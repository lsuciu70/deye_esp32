#include "NetworkManager.h"
#include "EvseClient.h"
#include "EvseManager.h"
#include "Logger.h"
#include "WebUi.h"
#include "config.h"
#include <ArduinoJson.h>
#include <ArduinoOTA.h>
#include <LsuWifi.h>
#include <Preferences.h>
#include <PubSubClient.h>
#include <WiFi.h>

// Obiecte de rețea instanțiate global, dar configurate strict în secvența setup
WiFiServer TelnetServer(TELNET_PORT);
WiFiClient TelnetClient;
WiFiClient WifiMqttClient;
PubSubClient MqttClient(WifiMqttClient);

bool inverterOnline = false;

// What the inverter is; set by setInverterInfo()
static bool inverterKnown = false;
static uint8_t inverterPhases = 3;
static uint8_t inverterPvInputs = 2;
static String inverterModel;
unsigned long lastAvailabilityMs = 0;

// Re-assert availability periodically so a late LWT can't stick
constexpr unsigned long AVAILABILITY_REPUBLISH_MS = 60UL * 1000UL;
unsigned long lastMqttRetry = 0;
unsigned long lastSuccessfulPublishMs = 0;

// Broker settings (NVS namespace "deyehub"); PubSubClient keeps a pointer to
// mqttHost, so it must stay in static storage.
static const char *PREFS_NAMESPACE = "deyehub";
char mqttHost[65] = "";
uint16_t mqttPort = 1883;
char mqttUser[65] = "";
char mqttPass[65] = "";
char mqttBase[97] = MQTT_DEFAULT_BASE_TOPIC;
char stateTopic[112] = "";
char availabilityTopic[112] = "";
char evseTopic[112] = "";
char evseProfileTopic[120] = "";

static void buildTopics() {
  snprintf(stateTopic, sizeof(stateTopic), "%s/state", mqttBase);
  snprintf(availabilityTopic, sizeof(availabilityTopic), "%s/availability",
           mqttBase);
  snprintf(evseTopic, sizeof(evseTopic), "%s/evse/state", mqttBase);
  snprintf(evseProfileTopic, sizeof(evseProfileTopic), "%s/evse/profile/set",
           mqttBase);
}

// Runs inside MqttClient.loop(): must not publish (shared buffer)
static void onMqttMessage(char *topic, uint8_t *payload, unsigned int length) {
  if (strcmp(topic, evseProfileTopic) != 0 || length > 32)
    return;
  String name;
  for (unsigned int i = 0; i < length; i++)
    name += (char)payload[i];
  if (EvseClient::enabled() && !EvseManager::setProfile(name))
    Logger::logPrintln("[EVSE] Unknown profile received over MQTT.");
}

// Leave the broker cleanly: a clean disconnect does not fire the LWT, so mark
// the sensors unavailable there first.
static void leaveBroker() {
  if (MqttClient.connected()) {
    MqttClient.publish(availabilityTopic, "offline", true);
    MqttClient.disconnect();
  }
}

char stateJson[2048] = "";
unsigned long stateJsonMs = 0;

constexpr unsigned long MQTT_PUBLISH_WATCHDOG_TIMEOUT_MS = 15UL * 60UL * 1000UL;
constexpr unsigned long MQTT_PUBLISH_WATCHDOG_REBOOT_DELAY_MS = 1000UL;

void NetworkManager::begin() {
  // Connects to a saved network or starts its own AP; owns the web server
  LsuWifi.setAppLink("/", "Dashboard");
  LsuWifi.setNav(SETUP_NAV_HTML);
  LsuWifi.begin();
  WiFi.setSleep(false);

  // OTA works on the external network and in AP mode (upload to 10.10.10.10)
  ArduinoOTA.setHostname(OTA_HOSTNAME);
  ArduinoOTA.begin();
  Logger::logPrintln("[SYSTEM] OTA Ready on " + LsuWifi.ip().toString());

  TelnetServer.begin();
  TelnetServer.setNoDelay(true);
  WebUi::begin();

  loadMqttSettings();
  MqttClient.setServer(mqttHost, mqttPort);
  MqttClient.setBufferSize(2048);
  MqttClient.setCallback(onMqttMessage);
  lastSuccessfulPublishMs = millis();
}

void NetworkManager::loop() {
  LsuWifi.loop();

  // The publish watchdog only runs while on an external network with MQTT
  // configured: in AP mode a reboot would drop a phone that is configuring.
  if (!LsuWifi.isConnected() || !mqttHost[0])
    lastSuccessfulPublishMs = millis();
  if (millis() - lastSuccessfulPublishMs >= MQTT_PUBLISH_WATCHDOG_TIMEOUT_MS) {
    Logger::logPrintln(
        "[ERROR] MQTT telemetry publish watchdog expired: no successful "
        "telemetry publish for 15 minutes. Rebooting ESP32...");
    delay(MQTT_PUBLISH_WATCHDOG_REBOOT_DELAY_MS);
    ESP.restart();
  }

  // 1. Gestiune Telnet Terminal & OTA
  handleTelnetClient();
  ArduinoOTA.handle();

  // 2. MQTT, only on an external network and with a broker configured
  if (LsuWifi.isConnected() && mqttHost[0]) {
    if (!MqttClient.connected()) {
      if (millis() - lastMqttRetry >= 5000) {
        lastMqttRetry = millis();
        Logger::logPrint("[MQTT] Connecting to broker...");
        // Fixed client ID: the broker drops a stale session (and fires its
        // LWT) at connect time, before we publish "online" below.
        const char *clientId = OTA_HOSTNAME;
        // LWT: broker marks every sensor unavailable if the hub drops off
        if (MqttClient.connect(clientId, mqttUser[0] ? mqttUser : nullptr,
                               mqttUser[0] ? mqttPass : nullptr,
                               availabilityTopic, 0, true, "offline")) {
          Logger::logPrintln(" SUCCESS.");
          if (inverterKnown)
            publishDiscoveryConfigs();
          publishEvseDiscovery();
          publishAvailability();
        } else {
          Logger::logPrintln(" FAILED.");
        }
      }
    } else {
      MqttClient.loop();
      if (millis() - lastAvailabilityMs >= AVAILABILITY_REPUBLISH_MS)
        publishAvailability();
    }
  }
}

void NetworkManager::loadMqttSettings() {
  Preferences p;
  p.begin(PREFS_NAMESPACE, false); // read-write so a fresh board creates it
  // isKey() first: getString() on a missing key logs an error in the core
  if (p.isKey("mqtt_host"))
    p.getString("mqtt_host", mqttHost, sizeof(mqttHost));
  mqttPort = p.getUShort("mqtt_port", 1883);
  if (p.isKey("mqtt_user"))
    p.getString("mqtt_user", mqttUser, sizeof(mqttUser));
  if (p.isKey("mqtt_pass"))
    p.getString("mqtt_pass", mqttPass, sizeof(mqttPass));
  if (p.isKey("mqtt_base"))
    p.getString("mqtt_base", mqttBase, sizeof(mqttBase));
  p.end();
  buildTopics();
  if (mqttHost[0])
    Logger::logPrintln("[MQTT] Broker " + String(mqttHost) + ":" +
                       String(mqttPort));
  else
    Logger::logPrintln("[MQTT] No broker configured, MQTT disabled.");
}

MqttSettings NetworkManager::mqttSettings() {
  return {mqttHost, mqttPort, mqttUser, mqttPass[0] != 0, mqttBase};
}

void NetworkManager::setMqttSettings(const String &host, uint16_t port,
                                     const String &user,
                                     const String *password,
                                     const String &baseTopic) {
  leaveBroker();

  strlcpy(mqttBase, baseTopic.c_str(), sizeof(mqttBase));
  buildTopics();
  strlcpy(mqttHost, host.c_str(), sizeof(mqttHost));
  mqttPort = port;
  strlcpy(mqttUser, user.c_str(), sizeof(mqttUser));
  if (password)
    strlcpy(mqttPass, password->c_str(), sizeof(mqttPass));

  Preferences p;
  p.begin(PREFS_NAMESPACE, false);
  p.putString("mqtt_host", mqttHost);
  p.putUShort("mqtt_port", mqttPort);
  p.putString("mqtt_user", mqttUser);
  p.putString("mqtt_pass", mqttPass);
  p.putString("mqtt_base", mqttBase);
  p.end();

  MqttClient.setServer(mqttHost, mqttPort);
  lastMqttRetry = millis() - 5000; // connect on the next loop
  lastSuccessfulPublishMs = millis();
  Logger::logPrintln(mqttHost[0] ? "[MQTT] Settings saved, broker " +
                                       String(mqttHost) + ":" + String(mqttPort)
                                 : String("[MQTT] Settings saved, MQTT disabled."));
}

void NetworkManager::resetMqttSettings() {
  leaveBroker();

  Preferences p;
  p.begin(PREFS_NAMESPACE, false);
  for (const char *key :
       {"mqtt_host", "mqtt_port", "mqtt_user", "mqtt_pass", "mqtt_base"})
    p.remove(key);
  p.end();

  mqttHost[0] = mqttUser[0] = mqttPass[0] = 0;
  mqttPort = 1883;
  strlcpy(mqttBase, MQTT_DEFAULT_BASE_TOPIC, sizeof(mqttBase));
  buildTopics();
  MqttClient.setServer(mqttHost, mqttPort);
  Logger::logPrintln("[MQTT] Settings reset, MQTT disabled.");
}

const char *NetworkManager::mqttStatus() {
  if (!mqttHost[0])
    return "disabled";
  return MqttClient.connected() ? "connected" : "disconnected";
}

void NetworkManager::handleTelnetClient() {
  if (TelnetServer.hasClient()) {
    if (!TelnetClient || !TelnetClient.connected()) {
      if (TelnetClient)
        TelnetClient.stop();
      TelnetClient = TelnetServer.available();
      TelnetClient.println(
          "\n--- Connected to Deye Hub Dynamic Network Engine ---");
    } else {
      TelnetServer.available().stop();
    }
  }
}

void NetworkManager::service() {
  handleTelnetClient();
  // Only the HTTP part: LsuWifi.loop() may block for seconds while rescanning
  LsuWifi.server().handleClient();
  ArduinoOTA.handle();
  if (!LsuWifi.isConnected())
    return;
  if (MqttClient.connected())
    MqttClient.loop();
}

void NetworkManager::publishAvailability() {
  if (!MqttClient.connected())
    return;
  MqttClient.publish(availabilityTopic,
                     inverterOnline ? "online" : "offline", true);
  lastAvailabilityMs = millis();
}

void NetworkManager::setInverterOnline(bool online) {
  if (online == inverterOnline)
    return;
  inverterOnline = online;
  Logger::logPrintln(online ? "[SYSTEM] Inverter data available (online)."
                            : "[ERROR] Inverter not responding, marking "
                              "sensors offline.");
  publishAvailability();
}

void NetworkManager::setInverterInfo(const InverterData &data) {
  inverterPhases = data.phases;
  inverterPvInputs = data.pvInputs;
  inverterModel = data.phases == 1
                      ? "SG0xLP1, " + String(data.ratedPower / 1000.0f, 1) +
                            " kW, single-phase"
                      : String("SUN-15K-SG05LP3");
  inverterKnown = true;
  if (MqttClient.connected())
    publishDiscoveryConfigs();
}

uint8_t NetworkManager::phases() { return inverterPhases; }
uint8_t NetworkManager::pvInputs() { return inverterPvInputs; }

bool NetworkManager::isInverterOnline() { return inverterOnline; }
const char *NetworkManager::lastStateJson() { return stateJson; }
unsigned long NetworkManager::lastStateMs() { return stateJsonMs; }

void NetworkManager::writeTelnet(const String &text) {
  if (TelnetClient && TelnetClient.connected()) {
    TelnetClient.print(text);
  }
}

// Whether this inverter has the value: L2 / L3 only on three-phase, PV2-PV4
// as many as there are inputs
static bool hasValue(const String &key) {
  if (inverterPhases == 1 &&
      (key.indexOf("_l2") >= 0 || key.indexOf("_l3") >= 0))
    return false;
  return !(key.startsWith("pv") && key[2] - '0' > inverterPvInputs);
}

void NetworkManager::sendHomeAssistantDiscovery(
    const String &sensor_name, const String &uniq_id, const String &unit,
    const String &device_class, const String &state_key,
    const String &state_class, int precision, bool diagnostic) {
  String topic = "homeassistant/sensor/deye_hub/" + uniq_id + "/config";
  if (!hasValue(state_key)) {
    // Empty = remove it, in case another inverter was used here before
    MqttClient.publish(topic.c_str(), "", true);
    return;
  }
  String payload = "{";
  payload += "\"name\":\"" + sensor_name + "\",";
  payload += "\"uniq_id\":\"deye_hub_" + uniq_id + "\",";
  payload += "\"stat_t\":\"" + String(stateTopic) + "\",";
  payload += "\"avty_t\":\"" + String(availabilityTopic) + "\",";
  if (diagnostic)
    payload += "\"ent_cat\":\"diagnostic\",";
  if (unit.length() > 0)
    payload += "\"unit_of_meas\":\"" + unit + "\",";
  if (device_class.length() > 0)
    payload += "\"dev_cla\":\"" + device_class + "\",";
  if (state_class.length() > 0)
    payload += "\"stat_cla\":\"" + state_class + "\",";
  payload += "\"val_tpl\":\"{{ value_json." + state_key + " | float }}\",";
  payload += "\"sug_dsp_prd\":" + String(precision) + ",";
  payload += "\"dev\":{\"ids\":[\"deye_inverter_hub\"],\"name\":\"Deye "
             "Inverter Bridge\",\"mf\":\"Deye\",\"mdl\":\"" + inverterModel + "\"}}";

  MqttClient.publish(topic.c_str(), payload.c_str(), true);
}

void NetworkManager::publishDiscoveryConfigs() {
  Logger::logPrintln(
      "[MQTT] Registering Discovery sensors in Home Assistant...");
  sendHomeAssistantDiscovery("PV1 Power", "pv1_power", "W", "power",
                             "pv1_power", "measurement", 0);
  sendHomeAssistantDiscovery("PV2 Power", "pv2_power", "W", "power",
                             "pv2_power", "measurement", 0);
  sendHomeAssistantDiscovery("Total Solar Power", "solar_power", "W", "power",
                             "solar_power", "measurement", 0);
  sendHomeAssistantDiscovery("PV1 Voltage", "pv1_voltage", "V", "voltage",
                             "pv1_voltage", "measurement", 2);
  sendHomeAssistantDiscovery("PV2 Voltage", "pv2_voltage", "V", "voltage",
                             "pv2_voltage", "measurement", 2);
  sendHomeAssistantDiscovery("PV1 Current", "pv1_current", "A", "current",
                             "pv1_current", "measurement", 1);
  sendHomeAssistantDiscovery("PV2 Current", "pv2_current", "A", "current",
                             "pv2_current", "measurement", 1);
  if (inverterPhases == 1) {
    for (int n = 3; n <= 4; n++) {
      const String name = "PV" + String(n), key = "pv" + String(n);
      sendHomeAssistantDiscovery(name + " Power", key + "_power", "W", "power",
                                 key + "_power", "measurement", 0);
      sendHomeAssistantDiscovery(name + " Voltage", key + "_voltage", "V",
                                 "voltage", key + "_voltage", "measurement", 2);
      sendHomeAssistantDiscovery(name + " Current", key + "_current", "A",
                                 "current", key + "_current", "measurement", 1);
    }
  }
  sendHomeAssistantDiscovery("Daily Production", "daily_production", "kWh",
                             "energy", "daily_production", "total_increasing",
                             1);
  sendHomeAssistantDiscovery("Total Production", "total_production", "kWh",
                             "energy", "total_production", "total_increasing",
                             1);
  sendHomeAssistantDiscovery("Battery Temperature", "battery_temperature", "°C",
                             "temperature", "battery_temperature",
                             "measurement", 1);
  sendHomeAssistantDiscovery("Battery Voltage", "battery_voltage", "V",
                             "voltage", "battery_voltage", "measurement", 2);
  sendHomeAssistantDiscovery("Battery SOC", "battery_soc", "%", "battery",
                             "battery_soc", "measurement", 0);
  sendHomeAssistantDiscovery("Battery Power", "battery_power", "W", "power",
                             "battery_power", "measurement", 0);
  sendHomeAssistantDiscovery("Battery Current", "battery_current", "A",
                             "current", "battery_current", "measurement", 2);
  sendHomeAssistantDiscovery("Daily Battery Charge", "daily_battery_charge",
                             "kWh", "energy", "daily_battery_charge",
                             "total_increasing", 1);
  sendHomeAssistantDiscovery("Daily Battery Discharge",
                             "daily_battery_discharge", "kWh", "energy",
                             "daily_battery_discharge", "total_increasing", 1);
  sendHomeAssistantDiscovery("Total Battery Charge", "total_battery_charge",
                             "kWh", "energy", "total_battery_charge",
                             "total_increasing", 1);
  sendHomeAssistantDiscovery("Total Battery Discharge",
                             "total_battery_discharge", "kWh", "energy",
                             "total_battery_discharge", "total_increasing", 1);
  sendHomeAssistantDiscovery("Total Grid Power", "total_grid_power", "W",
                             "power", "total_grid_power", "measurement", 0);
  sendHomeAssistantDiscovery("Grid Voltage L1", "grid_voltage_l1", "V",
                             "voltage", "grid_voltage_l1", "measurement", 2);
  sendHomeAssistantDiscovery("Grid Voltage L2", "grid_voltage_l2", "V",
                             "voltage", "grid_voltage_l2", "measurement", 2);
  sendHomeAssistantDiscovery("Grid Voltage L3", "grid_voltage_l3", "V",
                             "voltage", "grid_voltage_l3", "measurement", 2);
  sendHomeAssistantDiscovery("Inverter Current L1", "current_l1", "A", "current",
                             "current_l1", "measurement", 2);
  sendHomeAssistantDiscovery("Inverter Current L2", "current_l2", "A", "current",
                             "current_l2", "measurement", 2);
  sendHomeAssistantDiscovery("Inverter Current L3", "current_l3", "A", "current",
                             "current_l3", "measurement", 2);
  sendHomeAssistantDiscovery("Grid Current L1", "grid_current_l1", "A",
                             "current", "grid_current_l1", "measurement", 2);
  sendHomeAssistantDiscovery("Grid Current L2", "grid_current_l2", "A",
                             "current", "grid_current_l2", "measurement", 2);
  sendHomeAssistantDiscovery("Grid Current L3", "grid_current_l3", "A",
                             "current", "grid_current_l3", "measurement", 2);
  sendHomeAssistantDiscovery("Internal CT L1 Power", "internal_ct_l1_power",
                             "W", "power", "internal_ct_l1_power",
                             "measurement", 0);
  sendHomeAssistantDiscovery("Internal CT L2 Power", "internal_ct_l2_power",
                             "W", "power", "internal_ct_l2_power",
                             "measurement", 0);
  sendHomeAssistantDiscovery("Internal CT L3 Power", "internal_ct_l3_power",
                             "W", "power", "internal_ct_l3_power",
                             "measurement", 0);
  sendHomeAssistantDiscovery("External CT L1 Power", "external_ct_l1_power",
                             "W", "power", "external_ct_l1_power",
                             "measurement", 0);
  sendHomeAssistantDiscovery("External CT L2 Power", "external_ct_l2_power",
                             "W", "power", "external_ct_l2_power",
                             "measurement", 0);
  sendHomeAssistantDiscovery("External CT L3 Power", "external_ct_l3_power",
                             "W", "power", "external_ct_l3_power",
                             "measurement", 0);
  sendHomeAssistantDiscovery("Daily Energy Bought", "daily_energy_bought",
                             "kWh", "energy", "daily_energy_bought",
                             "total_increasing", 1);
  sendHomeAssistantDiscovery("Daily Energy Sold", "daily_energy_sold", "kWh",
                             "energy", "daily_energy_sold", "total_increasing",
                             1);
  sendHomeAssistantDiscovery("Total Energy Bought", "total_energy_bought",
                             "kWh", "energy", "total_energy_bought",
                             "total_increasing", 1);
  sendHomeAssistantDiscovery("Total Energy Sold", "total_energy_sold", "kWh",
                             "energy", "total_energy_sold", "total_increasing",
                             1);
  sendHomeAssistantDiscovery("Total Load Power", "total_load_power", "W",
                             "power", "total_load_power", "measurement", 0);
  sendHomeAssistantDiscovery("Load L1 Power", "load_l1_power", "W", "power",
                             "load_l1_power", "measurement", 0);
  sendHomeAssistantDiscovery("Load L2 Power", "load_l2_power", "W", "power",
                             "load_l2_power", "measurement", 0);
  sendHomeAssistantDiscovery("Load L3 Power", "load_l3_power", "W", "power",
                             "load_l3_power", "measurement", 0);
  sendHomeAssistantDiscovery("Load Voltage L1", "load_voltage_l1", "V",
                             "voltage", "load_voltage_l1", "measurement", 2);
  sendHomeAssistantDiscovery("Load Voltage L2", "load_voltage_l2", "V",
                             "voltage", "load_voltage_l2", "measurement", 2);
  sendHomeAssistantDiscovery("Load Voltage L3", "load_voltage_l3", "V",
                             "voltage", "load_voltage_l3", "measurement", 2);
  sendHomeAssistantDiscovery("Daily Load Consumption", "daily_load_consumption",
                             "kWh", "energy", "daily_load_consumption",
                             "total_increasing", 1);
  sendHomeAssistantDiscovery("Total Load Consumption", "total_load_consumption",
                             "kWh", "energy", "total_load_consumption",
                             "total_increasing", 1);
  sendHomeAssistantDiscovery("Inverter L1 Power", "inverter_l1_power", "W",
                             "power", "inverter_l1_power", "measurement", 0);
  sendHomeAssistantDiscovery("Inverter L2 Power", "inverter_l2_power", "W",
                             "power", "inverter_l2_power", "measurement", 0);
  sendHomeAssistantDiscovery("Inverter L3 Power", "inverter_l3_power", "W",
                             "power", "inverter_l3_power", "measurement", 0);
  sendHomeAssistantDiscovery("DC Temperature", "dc_temperature", "°C",
                             "temperature", "dc_temperature", "measurement", 1);
  sendHomeAssistantDiscovery("AC Temperature", "ac_temperature", "°C",
                             "temperature", "ac_temperature", "measurement", 1);

  sendHomeAssistantDiscovery("Inverter Work Mode Raw", "energy_work_mode", "",
                             "", "energy_work_mode", "", 0);
  sendHomeAssistantDiscovery("TOU Battery Capacity Stage 1", "tou_soc_stage1",
                             "%", "battery", "tou_soc_stage1", "measurement",
                             0);
  sendHomeAssistantDiscovery("TOU Battery Capacity Stage 2", "tou_soc_stage2",
                             "%", "battery", "tou_soc_stage2", "measurement",
                             0);
  sendHomeAssistantDiscovery("TOU Battery Capacity Stage 3", "tou_soc_stage3",
                             "%", "battery", "tou_soc_stage3", "measurement",
                             0);
  sendHomeAssistantDiscovery("TOU Battery Capacity Stage 4", "tou_soc_stage4",
                             "%", "battery", "tou_soc_stage4", "measurement",
                             0);
  sendHomeAssistantDiscovery("TOU Battery Capacity Stage 5", "tou_soc_stage5",
                             "%", "battery", "tou_soc_stage5", "measurement",
                             0);
  sendHomeAssistantDiscovery("TOU Battery Capacity Stage 6", "tou_soc_stage6",
                             "%", "battery", "tou_soc_stage6", "measurement",
                             0);

  sendHomeAssistantDiscovery("Modbus Failed Blocks", "modbus_failed_blocks", "",
                             "", "modbus_failed_blocks", "measurement", 0,
                             true);
}

void NetworkManager::publishState(const InverterData &data) {
  JsonDocument doc;
  doc["pv1_power"] = data.pv1Power;
  doc["pv2_power"] = data.pv2Power;
  doc["solar_power"] = data.solarPower();

  doc["pv1_voltage"] = serialized(String(data.pv1Volt, 2));
  doc["pv2_voltage"] = serialized(String(data.pv2Volt, 2));
  doc["pv1_current"] = serialized(String(data.pv1Curr, 1));
  doc["pv2_current"] = serialized(String(data.pv2Curr, 1));

  doc["daily_production"] = serialized(String(data.dailyProduction, 1));
  doc["total_production"] = serialized(String(data.totalProduction, 1));

  doc["battery_temperature"] = serialized(String(data.batTemp, 1));
  doc["battery_voltage"] = serialized(String(data.batVolt, 2));
  doc["battery_soc"] = data.batSoc;
  doc["battery_power"] = data.batPower;
  doc["battery_current"] = serialized(String(data.batCurr, 2));

  doc["daily_battery_charge"] = serialized(String(data.dailyBatCharge, 1));
  doc["daily_battery_discharge"] =
      serialized(String(data.dailyBatDischarge, 1));
  doc["total_battery_charge"] = serialized(String(data.totalBatCharge, 1));
  doc["total_battery_discharge"] =
      serialized(String(data.totalBatDischarge, 1));

  doc["total_grid_power"] = data.totalGridPower;
  doc["grid_voltage_l1"] = serialized(String(data.gridVoltL1, 2));
  doc["grid_voltage_l2"] = serialized(String(data.gridVoltL2, 2));
  doc["grid_voltage_l3"] = serialized(String(data.gridVoltL3, 2));
  doc["current_l1"] = serialized(String(data.currentL1, 2));
  doc["current_l2"] = serialized(String(data.currentL2, 2));
  doc["current_l3"] = serialized(String(data.currentL3, 2));
  doc["grid_current_l1"] = serialized(String(data.gridCurrL1, 2));
  doc["grid_current_l2"] = serialized(String(data.gridCurrL2, 2));
  doc["grid_current_l3"] = serialized(String(data.gridCurrL3, 2));

  doc["internal_ct_l1_power"] = data.intCtL1;
  doc["internal_ct_l2_power"] = data.intCtL2;
  doc["internal_ct_l3_power"] = data.intCtL3;
  doc["external_ct_l1_power"] = data.extCtL1;
  doc["external_ct_l2_power"] = data.extCtL2;
  doc["external_ct_l3_power"] = data.extCtL3;

  doc["daily_energy_bought"] = serialized(String(data.dailyEnergyBought, 1));
  doc["daily_energy_sold"] = serialized(String(data.dailyEnergySold, 1));
  doc["total_energy_bought"] = serialized(String(data.totalEnergyBought, 1));
  doc["total_energy_sold"] = serialized(String(data.totalEnergySold, 1));

  doc["total_load_power"] = data.totalLoadPower;
  doc["load_l1_power"] = data.loadL1Power;
  doc["load_l2_power"] = data.loadL2Power;
  doc["load_l3_power"] = data.loadL3Power;
  doc["load_voltage_l1"] = serialized(String(data.loadVoltL1, 2));
  doc["load_voltage_l2"] = serialized(String(data.loadVoltL2, 2));
  doc["load_voltage_l3"] = serialized(String(data.loadVoltL3, 2));

  doc["daily_load_consumption"] = serialized(String(data.dailyLoadCons, 1));
  doc["total_load_consumption"] = serialized(String(data.totalLoadCons, 1));

  doc["inverter_l1_power"] = data.invL1Power;
  doc["inverter_l2_power"] = data.invL2Power;
  doc["inverter_l3_power"] = data.invL3Power;

  doc["dc_temperature"] = serialized(String(data.dcTemp, 1));
  doc["ac_temperature"] = serialized(String(data.acTemp, 1));

  doc["energy_work_mode"] = data.workModeRaw;
  doc["tou_soc_stage1"] = data.touSoc[0];
  doc["tou_soc_stage2"] = data.touSoc[1];
  doc["tou_soc_stage3"] = data.touSoc[2];
  doc["tou_soc_stage4"] = data.touSoc[3];
  doc["tou_soc_stage5"] = data.touSoc[4];
  doc["tou_soc_stage6"] = data.touSoc[5];

  doc["modbus_failed_blocks"] = data.modbusFailedBlocks;

  if (data.phases == 1) {
    doc["pv3_power"] = data.pv3Power;
    doc["pv3_voltage"] = serialized(String(data.pv3Volt, 2));
    doc["pv3_current"] = serialized(String(data.pv3Curr, 1));
    doc["pv4_power"] = data.pv4Power;
    doc["pv4_voltage"] = serialized(String(data.pv4Volt, 2));
    doc["pv4_current"] = serialized(String(data.pv4Curr, 1));
    // Leave out what this inverter does not have
    for (const char *key :
         {"grid_voltage_l2", "grid_voltage_l3", "current_l2", "current_l3",
          "grid_current_l2", "grid_current_l3", "internal_ct_l2_power",
          "internal_ct_l3_power", "external_ct_l2_power",
          "external_ct_l3_power", "load_l2_power", "load_l3_power",
          "load_voltage_l2", "load_voltage_l3", "inverter_l2_power",
          "inverter_l3_power"})
      doc.remove(key);
    for (int n = data.pvInputs + 1; n <= 4; n++)
      for (const char *suffix : {"_power", "_voltage", "_current"})
        doc.remove("pv" + String(n) + suffix);
  }

  // Cached for the web dashboard even when MQTT is down
  serializeJson(doc, stateJson);
  stateJsonMs = millis();

  if (MqttClient.connected() && MqttClient.publish(stateTopic, stateJson)) {
    lastSuccessfulPublishMs = millis();
  }
}

void NetworkManager::publishEvseState() {
  String json = EvseManager::stateJson();
  if (json.length() && MqttClient.connected())
    MqttClient.publish(evseTopic, json.c_str());
}

static void addEvseDevice(JsonDocument &doc) {
  JsonObject dev = doc["dev"].to<JsonObject>();
  dev["ids"][0] = "deye_hub_evse";
  dev["name"] = "Deye EV Charger";
  dev["mf"] = "Deye";
  dev["mdl"] = "SUN-EVSE22K01";
}

void NetworkManager::publishEvseDiscovery() {
  if (!MqttClient.connected())
    return;
  struct Sensor {
    const char *name, *key, *unit, *deviceClass, *stateClass;
    bool diagnostic;
  };
  static const Sensor SENSORS[] = {
      {"State", "state", "", "", "", false},
      {"Charging Power", "power", "W", "power", "measurement", false},
      {"Power Limit", "power_limit", "W", "power", "measurement", false},
      {"Energy Today", "energy_today", "kWh", "energy", "total_increasing",
       false},
      {"Total Energy", "energy_total", "kWh", "energy", "total_increasing",
       false},
      {"Power L1", "power_l1", "W", "power", "measurement", false},
      {"Power L2", "power_l2", "W", "power", "measurement", false},
      {"Power L3", "power_l3", "W", "power", "measurement", false},
      {"Current L1", "current_l1", "A", "current", "measurement", false},
      {"Current L2", "current_l2", "A", "current", "measurement", false},
      {"Current L3", "current_l3", "A", "current", "measurement", false},
      {"Voltage L1", "voltage_l1", "V", "voltage", "measurement", false},
      {"Voltage L2", "voltage_l2", "V", "voltage", "measurement", false},
      {"Voltage L3", "voltage_l3", "V", "voltage", "measurement", false},
      {"Relay 1 Temperature", "relay1_temperature", "°C", "temperature",
       "measurement", true},
      {"Relay 2 Temperature", "relay2_temperature", "°C", "temperature",
       "measurement", true},
      {"Profile Status", "profile_status", "", "", "", false},
      {"Limit Writes", "limit_writes", "", "", "total_increasing", true},
      {"State Raw", "state_raw", "", "", "", true},
      {"Last Stop Reason Raw", "stop_reason", "", "", "", true},
  };
  const bool enabled = EvseClient::enabled();
  for (const Sensor &s : SENSORS) {
    String id = String("deye_hub_evse_") + s.key;
    String topic = "homeassistant/sensor/deye_hub/evse_" + String(s.key) +
                   "/config";
    String payload; // empty = remove the sensor
    if (enabled) {
      JsonDocument doc;
      doc["name"] = s.name;
      doc["uniq_id"] = id;
      doc["stat_t"] = evseTopic;
      doc["val_tpl"] = String("{{ value_json.") + s.key + " }}";
      // Unavailable when readings stop, whether the charger or the hub is off
      doc["exp_aft"] = 60;
      if (s.unit[0])
        doc["unit_of_meas"] = s.unit;
      if (s.deviceClass[0])
        doc["dev_cla"] = s.deviceClass;
      if (s.stateClass[0])
        doc["stat_cla"] = s.stateClass;
      if (s.diagnostic)
        doc["ent_cat"] = "diagnostic";
      addEvseDevice(doc);
      serializeJson(doc, payload);
    }
    MqttClient.publish(topic.c_str(), payload.c_str(), true);
  }

  // Charging profile, selectable in Home Assistant
  String payload;
  if (enabled) {
    JsonDocument doc;
    doc["name"] = "Charging Profile";
    doc["uniq_id"] = "deye_hub_evse_profile";
    doc["stat_t"] = evseTopic;
    doc["val_tpl"] = "{{ value_json.profile }}";
    doc["cmd_t"] = evseProfileTopic;
    for (const char *name : {"Free charging", "Solar only", "Local only"})
      doc["options"].add(name);
    addEvseDevice(doc);
    serializeJson(doc, payload);
    MqttClient.subscribe(evseProfileTopic);
  } else {
    MqttClient.unsubscribe(evseProfileTopic);
  }
  MqttClient.publish("homeassistant/select/deye_hub/evse_profile/config",
                     payload.c_str(), true);
}
