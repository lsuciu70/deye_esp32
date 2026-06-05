#include "config.h"
#include "config_modbus.h"
#include <Arduino.h>
#include <ArduinoOTA.h>
#include <HardwareSerial.h>
#include <ModbusMaster.h>
#include <PubSubClient.h>
#include <WiFi.h>

// Hardware and Communication Instances
HardwareSerial MySerial(1);
ModbusMaster InverterNode;
WiFiServer TelnetServer(TELNET_PORT);
WiFiClient TelnetClient;
WiFiClient WifiMqttClient;
PubSubClient MqttClient(WifiMqttClient);

unsigned long lastModbusPoll = 0;

// Dual-Output Logging Utilities
void logPrint(const String &text) {
  Serial.print(text);
  if (TelnetClient && TelnetClient.connected())
    TelnetClient.print(text);
}

void logPrintln(const String &text) {
  Serial.println(text);
  if (TelnetClient && TelnetClient.connected())
    TelnetClient.println(text);
}

// RS485 Transceiver Direction Control Callbacks
void preTransmission() { digitalWrite(MODBUS_RTS_PIN, HIGH); }
void postTransmission() { digitalWrite(MODBUS_RTS_PIN, LOW); }

// Telnet Monitoring Session Linker
void handleTelnetConnection() {
  if (TelnetServer.hasClient()) {
    if (!TelnetClient || !TelnetClient.connected()) {
      if (TelnetClient)
        TelnetClient.stop();
      TelnetClient = TelnetServer.available();
      TelnetClient.println(
          "\n--- Connected to Deye Micro-Chunk Production Engine ---");
    } else {
      TelnetServer.available().stop();
    }
  }
}

// Home Assistant MQTT Discovery Auto-Configurator Packet Engine
void sendHomeAssistantDiscovery(const String &sensor_name,
                                const String &uniq_id, const String &unit,
                                const String &device_class,
                                const String &state_key,
                                const String &state_class, int precision = 1) {
  String topic = "homeassistant/sensor/deye_hub/" + uniq_id + "/config";
  String payload = "{"
                   "\"name\":\"" +
                   sensor_name +
                   "\","
                   "\"uniq_id\":\"deye_hub_" +
                   uniq_id +
                   "\","
                   "\"stat_t\":\"" +
                   String(MQTT_STATE_TOPIC) +
                   "\","
                   "\"unit_of_meas\":\"" +
                   unit +
                   "\","
                   "\"dev_cla\":\"" +
                   device_class +
                   "\","
                   "\"stat_cla\":\"" +
                   state_class +
                   "\","
                   "\"val_tpl\":\"{{ value_json." +
                   state_key +
                   " | float }}\"," // Explicit Jinja2 float parse enforcement
                   "\"sug_dsp_prd\":" +
                   String(precision) +
                   "," // Explicit Lovelace GUI display precision enforcement
                   "\"dev\":{"
                   "\"ids\":[\"deye_inverter_hub\"],"
                   "\"name\":\"Deye Inverter Bridge\","
                   "\"mf\":\"Deye\","
                   "\"mdl\":\"SUN-15K-SG05LP3\""
                   "}"
                   "}";
  MqttClient.publish(topic.c_str(), payload.c_str(),
                     true); // Persistent retention enabled for discovery
}

// Global Discovery Manifest Deployment
void publishDiscoveryConfigs() {
  logPrintln(
      "Publishing absolute YAML layout with precise float decorators to HA...");

  // Solar Group
  sendHomeAssistantDiscovery("PV1 Power", "pv1_power", "W", "power",
                             "pv1_power", "measurement", 0);
  sendHomeAssistantDiscovery("PV2 Power", "pv2_power", "W", "power",
                             "pv2_power", "measurement", 0);
  sendHomeAssistantDiscovery("PV1 Voltage", "pv1_voltage", "V", "voltage",
                             "pv1_voltage", "measurement",
                             2); // Set to 2 decimals
  sendHomeAssistantDiscovery("PV2 Voltage", "pv2_voltage", "V", "voltage",
                             "pv2_voltage", "measurement",
                             2); // Set to 2 decimals
  sendHomeAssistantDiscovery("PV1 Current", "pv1_current", "A", "current",
                             "pv1_current", "measurement", 1);
  sendHomeAssistantDiscovery("PV2 Current", "pv2_current", "A", "current",
                             "pv2_current", "measurement", 1);
  sendHomeAssistantDiscovery("Daily Production", "daily_production", "kWh",
                             "energy", "daily_production", "total_increasing",
                             1);
  sendHomeAssistantDiscovery("Total Production", "total_production", "kWh",
                             "energy", "total_production", "total_increasing",
                             1);

  // Battery Group
  sendHomeAssistantDiscovery("Battery Temperature", "battery_temperature", "°C",
                             "temperature", "battery_temperature",
                             "measurement", 1);
  sendHomeAssistantDiscovery("Battery Voltage", "battery_voltage", "V",
                             "voltage", "battery_voltage", "measurement",
                             2); // Set to 2 decimals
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

  // Grid Group
  sendHomeAssistantDiscovery("Total Grid Power", "total_grid_power", "W",
                             "power", "total_grid_power", "measurement", 0);
  sendHomeAssistantDiscovery("Grid Voltage L1", "grid_voltage_l1", "V",
                             "voltage", "grid_voltage_l1", "measurement",
                             2); // Set to 2 decimals
  sendHomeAssistantDiscovery("Grid Voltage L2", "grid_voltage_l2", "V",
                             "voltage", "grid_voltage_l2", "measurement",
                             2); // Set to 2 decimals
  sendHomeAssistantDiscovery("Grid Voltage L3", "grid_voltage_l3", "V",
                             "voltage", "grid_voltage_l3", "measurement",
                             2); // Set to 2 decimals
  sendHomeAssistantDiscovery("Current L1", "current_l1", "A", "current",
                             "current_l1", "measurement", 2);
  sendHomeAssistantDiscovery("Current L2", "current_l2", "A", "current",
                             "current_l2", "measurement", 2);
  sendHomeAssistantDiscovery("Current L3", "current_l3", "A", "current",
                             "current_l3", "measurement", 2);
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
  sendHomeAssistantDiscovery("Total Grid Production", "total_grid_production",
                             "kWh", "energy", "total_grid_production",
                             "total_increasing", 1);

  // Load Group
  sendHomeAssistantDiscovery("Total Load Power", "total_load_power", "W",
                             "power", "total_load_power", "measurement", 0);
  sendHomeAssistantDiscovery("Load L1 Power", "load_l1_power", "W", "power",
                             "load_l1_power", "measurement", 0);
  sendHomeAssistantDiscovery("Load L2 Power", "load_l2_power", "W", "power",
                             "load_l2_power", "measurement", 0);
  sendHomeAssistantDiscovery("Load L3 Power", "load_l3_power", "W", "power",
                             "load_l3_power", "measurement", 0);
  sendHomeAssistantDiscovery("Load Voltage L1", "load_voltage_l1", "V",
                             "voltage", "load_voltage_l1", "measurement",
                             2); // Set to 2 decimals
  sendHomeAssistantDiscovery("Load Voltage L2", "load_voltage_l2", "V",
                             "voltage", "load_voltage_l2", "measurement",
                             2); // Set to 2 decimals
  sendHomeAssistantDiscovery("Load Voltage L3", "load_voltage_l3", "V",
                             "voltage", "load_voltage_l3", "measurement",
                             2); // Set to 2 decimals
  sendHomeAssistantDiscovery("Daily Load Consumption", "daily_load_consumption",
                             "kWh", "energy", "daily_load_consumption",
                             "total_increasing", 1);
  sendHomeAssistantDiscovery("Total Load Consumption", "total_load_consumption",
                             "kWh", "energy", "total_load_consumption",
                             "total_increasing", 1);

  // Inverter Group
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
}

// MQTT Session Connector
void reconnectMqtt() {
  while (!MqttClient.connected()) {
    logPrint("Connecting to MQTT Broker (" + String(MQTT_SERVER) + ")...");
    String clientId = "DeyeChunkHub-" + String(random(0xffff), HEX);
    if (MqttClient.connect(clientId.c_str())) {
      logPrintln(" SUCCESS.");
      publishDiscoveryConfigs();
    } else {
      delay(5000);
    }
  }
}

// Basic Modbus Transformation Utility Wrappers
uint16_t parseRule1Unsigned(uint16_t rawValue) { return rawValue; }
int16_t parseRule2Signed(uint16_t rawValue) { return (int16_t)rawValue; }

// Solarman YAML Rule 3 Bit Stitching: Low Word followed by High Word (+1)
uint32_t parseYamlRule3U32(uint16_t lowWord, uint16_t highWord) {
  return ((uint32_t)highWord << 16) | lowWord;
}

// Adaptive Temperature Parser with 1000 Compensation Offset Scaling
float parseYamlTemperature(uint16_t rawValue) {
  int16_t signedVal = (int16_t)rawValue;
  if (signedVal >= 1000) {
    return ((float)signedVal - 1000.0f) * 0.1f;
  }
  return (float)signedVal * 0.1f;
}

void setup() {
  Serial.begin(115200);
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
  }

  TelnetServer.begin();
  TelnetServer.setNoDelay(true);
  ArduinoOTA.setHostname(OTA_HOSTNAME);
  ArduinoOTA.begin();

  pinMode(MODBUS_RTS_PIN, OUTPUT);
  digitalWrite(MODBUS_RTS_PIN, LOW);
  MySerial.begin(9600, SERIAL_8N1, MODBUS_RX_PIN, MODBUS_TX_PIN);
  InverterNode.begin(DEYE_SLAVE_ID, MySerial);
  InverterNode.preTransmission(preTransmission);
  InverterNode.postTransmission(postTransmission);

  MqttClient.setServer(MQTT_SERVER, MQTT_PORT);
  MqttClient.setBufferSize(2048);
}

void loop() {
  ArduinoOTA.handle();
  handleTelnetConnection();
  if (!MqttClient.connected())
    reconnectMqtt();
  MqttClient.loop();

  if (millis() - lastModbusPoll >= MODBUS_POLL_INTERVAL_MS) {
    lastModbusPoll = millis();

    bool bA = false, b1 = false, b2a = false, b2b = false, bD = false,
         bE = false, bF = false, bG = false;

    // Allocate Local Telemetry Target Runtime Buffers
    float batTemp = 0, batVolt = 0, batCurr = 0;
    uint16_t batSoc = 0;
    int16_t batPower = 0;
    float gridVoltL1 = 0, gridVoltL2 = 0, gridVoltL3 = 0;
    float currentL1 = 0, currentL2 = 0, currentL3 = 0;
    int16_t intCtL1 = 0, intCtL2 = 0, intCtL3 = 0, extCtL1 = 0, extCtL2 = 0,
            extCtL3 = 0, totalGridPower = 0;
    int16_t invL1Power = 0, invL2Power = 0, invL3Power = 0;
    float loadVoltL1 = 0, loadVoltL2 = 0, loadVoltL3 = 0;
    uint16_t loadL1Power = 0, loadL2Power = 0, loadL3Power = 0,
             totalLoadPower = 0;
    uint16_t pv1Power = 0, pv2Power = 0;
    float pv1Volt = 0, pv2Volt = 0, pv1Curr = 0, pv2Curr = 0;
    float dcTemp = 0, acTemp = 0;

    float dailyBatCharge = 0, dailyBatDischarge = 0, dailyEnergyBought = 0,
          dailyEnergySold = 0, dailyLoadCons = 0, dailyProduction = 0;
    float totalBatCharge = 0, totalBatDischarge = 0, totalEnergyBought = 0,
          totalEnergySold = 0, totalLoadCons = 0, totalProduction = 0,
          totalGridProd = 0;

    // --- TRANSACTION A: HISTORICAL ENERGIES (514 - 537) ---
    uint8_t rA = InverterNode.readHoldingRegisters(BA_START, BA_COUNT);
    if (rA == InverterNode.ku8MBSuccess) {
      dailyBatCharge =
          InverterNode.getResponseBuffer(OFF_DAILY_BAT_CHARGE) * 0.1f;
      dailyBatDischarge =
          InverterNode.getResponseBuffer(OFF_DAILY_BAT_DISCHARGE) * 0.1f;
      dailyEnergyBought =
          InverterNode.getResponseBuffer(OFF_DAILY_ENERGY_BOUGHT) * 0.1f;
      dailyEnergySold =
          InverterNode.getResponseBuffer(OFF_DAILY_ENERGY_SOLD) * 0.1f;
      dailyLoadCons =
          InverterNode.getResponseBuffer(OFF_DAILY_LOAD_CONS) * 0.1f;
      dailyProduction =
          InverterNode.getResponseBuffer(OFF_DAILY_PRODUCTION) * 0.1f;

      totalBatCharge =
          parseYamlRule3U32(
              InverterNode.getResponseBuffer(OFF_TOTAL_BAT_CHARGE),
              InverterNode.getResponseBuffer(OFF_TOTAL_BAT_CHARGE + 1)) *
          0.1f;
      totalBatDischarge =
          parseYamlRule3U32(
              InverterNode.getResponseBuffer(OFF_TOTAL_BAT_DISCHARGE),
              InverterNode.getResponseBuffer(OFF_TOTAL_BAT_DISCHARGE + 1)) *
          0.1f;
      totalEnergyBought =
          parseYamlRule3U32(
              InverterNode.getResponseBuffer(OFF_TOTAL_ENERGY_BOUGHT),
              InverterNode.getResponseBuffer(OFF_TOTAL_ENERGY_BOUGHT + 1)) *
          0.1f;
      totalEnergySold =
          parseYamlRule3U32(
              InverterNode.getResponseBuffer(OFF_TOTAL_ENERGY_SOLD),
              InverterNode.getResponseBuffer(OFF_TOTAL_ENERGY_SOLD + 1)) *
          0.1f;
      totalLoadCons =
          parseYamlRule3U32(
              InverterNode.getResponseBuffer(OFF_TOTAL_LOAD_CONS),
              InverterNode.getResponseBuffer(OFF_TOTAL_LOAD_CONS + 1)) *
          0.1f;
      totalProduction =
          parseYamlRule3U32(
              InverterNode.getResponseBuffer(OFF_TOTAL_PRODUCTION),
              InverterNode.getResponseBuffer(OFF_TOTAL_PRODUCTION + 1)) *
          0.1f;
      totalGridProd =
          parseYamlRule3U32(
              InverterNode.getResponseBuffer(OFF_TOTAL_GRID_PROD),
              InverterNode.getResponseBuffer(OFF_TOTAL_GRID_PROD + 1)) *
          0.1f;
      bA = true;
    }
    delay(20);

    // --- TRANSACTION 1: BATTERY STATUS (586 - 591) ---
    uint8_t r1 = InverterNode.readHoldingRegisters(B1_START, B1_COUNT);
    if (r1 == InverterNode.ku8MBSuccess) {
      batTemp = parseYamlTemperature(
          InverterNode.getResponseBuffer(OFF_BAT_TEMPERATURE));
      batVolt =
          parseRule1Unsigned(InverterNode.getResponseBuffer(OFF_BAT_VOLTAGE)) *
          0.01f;
      batSoc = parseRule1Unsigned(InverterNode.getResponseBuffer(OFF_BAT_SOC));
      batPower =
          parseRule2Signed(InverterNode.getResponseBuffer(OFF_BAT_POWER));
      batCurr =
          parseRule2Signed(InverterNode.getResponseBuffer(OFF_BAT_CURRENT)) *
          0.01f;
      b1 = true;
    }
    delay(20);

    // --- TRANSACTION 2A: GRID AC PART 1 (598 - 617) ---
    uint8_t r2a = InverterNode.readHoldingRegisters(B2A_START, B2A_COUNT);
    if (r2a == InverterNode.ku8MBSuccess) {
      gridVoltL1 = parseRule1Unsigned(
                       InverterNode.getResponseBuffer(OFF_GRID_VOLTAGE_L1)) *
                   0.1f;
      gridVoltL2 = parseRule1Unsigned(
                       InverterNode.getResponseBuffer(OFF_GRID_VOLTAGE_L2)) *
                   0.1f;
      gridVoltL3 = parseRule1Unsigned(
                       InverterNode.getResponseBuffer(OFF_GRID_VOLTAGE_L3)) *
                   0.1f;
      intCtL1 =
          parseRule2Signed(InverterNode.getResponseBuffer(OFF_INTERNAL_CT_L1));
      intCtL2 =
          parseRule2Signed(InverterNode.getResponseBuffer(OFF_INTERNAL_CT_L2));
      intCtL3 =
          parseRule2Signed(InverterNode.getResponseBuffer(OFF_INTERNAL_CT_L3));

      currentL1 = parseRule2Signed(
                      InverterNode.getResponseBuffer(OFF_GRID_CURRENT_L1)) *
                  0.01f;
      currentL2 = parseRule2Signed(
                      InverterNode.getResponseBuffer(OFF_GRID_CURRENT_L2)) *
                  0.01f;
      currentL3 = parseRule2Signed(
                      InverterNode.getResponseBuffer(OFF_GRID_CURRENT_L3)) *
                  0.01f;

      extCtL1 =
          parseRule2Signed(InverterNode.getResponseBuffer(OFF_EXTERNAL_CT_L1));
      extCtL2 =
          parseRule2Signed(InverterNode.getResponseBuffer(OFF_EXTERNAL_CT_L2));
      b2a = true;
    }
    delay(20);

    // --- TRANSACTION 2B: GRID AC PART 2 (618 - 635) ---
    uint8_t r2b = InverterNode.readHoldingRegisters(B2B_START, B2B_COUNT);
    if (r2b == InverterNode.ku8MBSuccess) {
      extCtL3 =
          parseRule2Signed(InverterNode.getResponseBuffer(OFF_EXTERNAL_CT_L3));
      totalGridPower = parseRule2Signed(
          InverterNode.getResponseBuffer(OFF_TOTAL_GRID_POWER));
      invL1Power = parseRule2Signed(
          InverterNode.getResponseBuffer(OFF_INVERTER_L1_POWER));
      invL2Power = parseRule2Signed(
          InverterNode.getResponseBuffer(OFF_INVERTER_L2_POWER));
      invL3Power = parseRule2Signed(
          InverterNode.getResponseBuffer(OFF_INVERTER_L3_POWER));
      b2b = true;
    }
    delay(20);

    // --- TRANSACTION D: INVERTER CURRENT (630 - 635) ---
    uint8_t rD = InverterNode.readHoldingRegisters(BD_START, BD_COUNT);
    if (rD == InverterNode.ku8MBSuccess) {
      currentL1 =
          parseRule2Signed(InverterNode.getResponseBuffer(OFF_CURRENT_L1)) *
          0.01f;
      currentL2 =
          parseRule2Signed(InverterNode.getResponseBuffer(OFF_CURRENT_L2)) *
          0.01f;
      currentL3 =
          parseRule2Signed(InverterNode.getResponseBuffer(OFF_CURRENT_L3)) *
          0.01f;
      invL1Power = parseRule2Signed(
          InverterNode.getResponseBuffer(OFF_INVERTER_L1_POWER_D));
      invL2Power = parseRule2Signed(
          InverterNode.getResponseBuffer(OFF_INVERTER_L2_POWER_D));
      invL3Power = parseRule2Signed(
          InverterNode.getResponseBuffer(OFF_INVERTER_L3_POWER_D));
      bD = true;
    }
    delay(20);

    // --- TRANSACTION E: LOAD AC TELEMETRY (644 - 653) ---
    uint8_t rE = InverterNode.readHoldingRegisters(BE_START, BE_COUNT);
    if (rE == InverterNode.ku8MBSuccess) {
      loadVoltL1 = parseRule1Unsigned(
                       InverterNode.getResponseBuffer(OFF_LOAD_VOLTAGE_L1)) *
                   0.1f;
      loadVoltL2 = parseRule1Unsigned(
                       InverterNode.getResponseBuffer(OFF_LOAD_VOLTAGE_L2)) *
                   0.1f;
      loadVoltL3 = parseRule1Unsigned(
                       InverterNode.getResponseBuffer(OFF_LOAD_VOLTAGE_L3)) *
                   0.1f;
      loadL1Power =
          parseRule1Unsigned(InverterNode.getResponseBuffer(OFF_LOAD_L1_POWER));
      loadL2Power =
          parseRule1Unsigned(InverterNode.getResponseBuffer(OFF_LOAD_L2_POWER));
      loadL3Power =
          parseRule1Unsigned(InverterNode.getResponseBuffer(OFF_LOAD_L3_POWER));
      totalLoadPower = parseRule1Unsigned(
          InverterNode.getResponseBuffer(OFF_TOTAL_LOAD_POWER));
      bE = true;
    }
    delay(20);

    // --- TRANSACTION F: SOLAR PV REGISTERS (672 - 679) ---
    uint8_t rF = InverterNode.readHoldingRegisters(BF_START, BF_COUNT);
    if (rF == InverterNode.ku8MBSuccess) {
      pv1Power =
          parseRule1Unsigned(InverterNode.getResponseBuffer(OFF_PV1_POWER));
      pv2Power =
          parseRule1Unsigned(InverterNode.getResponseBuffer(OFF_PV2_POWER));
      pv1Volt =
          parseRule1Unsigned(InverterNode.getResponseBuffer(OFF_PV1_VOLTAGE)) *
          0.1f;
      pv2Volt =
          parseRule1Unsigned(InverterNode.getResponseBuffer(OFF_PV2_VOLTAGE)) *
          0.1f;
      pv1Curr =
          parseRule1Unsigned(InverterNode.getResponseBuffer(OFF_PV1_CURRENT)) *
          0.1f;
      pv2Curr =
          parseRule1Unsigned(InverterNode.getResponseBuffer(OFF_PV2_CURRENT)) *
          0.1f;
      bF = true;
    }
    delay(20);

    // --- TRANSACTION G: INVERTER TEMPERATURES NATIVE ALIGNED (540 - 541) ---
    uint8_t rG = InverterNode.readHoldingRegisters(BG_START, BG_COUNT);
    if (rG == InverterNode.ku8MBSuccess) {
      dcTemp = parseYamlTemperature(
          InverterNode.getResponseBuffer(OFF_DC_TEMPERATURE));
      acTemp = parseYamlTemperature(
          InverterNode.getResponseBuffer(OFF_AC_TEMPERATURE));
      bG = true;
    }

    // Packet Consolidation and MQTT Data Streaming Pipeline
    if (bA && b1 && b2a && b2b && bD && bE && bF && bG) {
      String jsonPayload = "{"
                           "\"pv1_power\":" +
                           String(pv1Power) +
                           ","
                           "\"pv2_power\":" +
                           String(pv2Power) +
                           ","
                           "\"solar_power\":" +
                           String(pv1Power + pv2Power) +
                           ","
                           "\"pv1_voltage\":" +
                           String(pv1Volt, 2) +
                           "," // Explicit 2 decimal precision format
                           "\"pv2_voltage\":" +
                           String(pv2Volt, 2) +
                           "," // Explicit 2 decimal precision format
                           "\"pv1_current\":" +
                           String(pv1Curr, 1) +
                           ","
                           "\"pv2_current\":" +
                           String(pv2Curr, 1) +
                           ","
                           "\"daily_production\":" +
                           String(dailyProduction, 1) +
                           ","
                           "\"total_production\":" +
                           String(totalProduction, 1) +
                           ","
                           "\"battery_temperature\":" +
                           String(batTemp, 1) +
                           ","
                           "\"battery_voltage\":" +
                           String(batVolt, 2) +
                           "," // Explicit 2 decimal precision format
                           "\"battery_soc\":" +
                           String(batSoc) +
                           ","
                           "\"battery_power\":" +
                           String(batPower) +
                           ","
                           "\"battery_current\":" +
                           String(batCurr, 2) +
                           ","
                           "\"daily_battery_charge\":" +
                           String(dailyBatCharge, 1) +
                           ","
                           "\"daily_battery_discharge\":" +
                           String(dailyBatDischarge, 1) +
                           ","
                           "\"total_battery_charge\":" +
                           String(totalBatCharge, 1) +
                           ","
                           "\"total_battery_discharge\":" +
                           String(totalBatDischarge, 1) +
                           ","
                           "\"total_grid_power\":" +
                           String(totalGridPower) +
                           ","
                           "\"grid_voltage_l1\":" +
                           String(gridVoltL1, 2) +
                           "," // Explicit 2 decimal precision format
                           "\"grid_voltage_l2\":" +
                           String(gridVoltL2, 2) +
                           "," // Explicit 2 decimal precision format
                           "\"grid_voltage_l3\":" +
                           String(gridVoltL3, 2) +
                           "," // Explicit 2 decimal precision format
                           "\"current_l1\":" +
                           String(currentL1, 2) +
                           ","
                           "\"current_l2\":" +
                           String(currentL2, 2) +
                           ","
                           "\"current_l3\":" +
                           String(currentL3, 2) +
                           ","
                           "\"internal_ct_l1_power\":" +
                           String(intCtL1) +
                           ","
                           "\"internal_ct_l2_power\":" +
                           String(intCtL2) +
                           ","
                           "\"internal_ct_l3_power\":" +
                           String(intCtL3) +
                           ","
                           "\"external_ct_l1_power\":" +
                           String(extCtL1) +
                           ","
                           "\"external_ct_l2_power\":" +
                           String(extCtL2) +
                           ","
                           "\"external_ct_l3_power\":" +
                           String(extCtL3) +
                           ","
                           "\"daily_energy_bought\":" +
                           String(dailyEnergyBought, 1) +
                           ","
                           "\"daily_energy_sold\":" +
                           String(dailyEnergySold, 1) +
                           ","
                           "\"total_energy_bought\":" +
                           String(totalEnergyBought, 1) +
                           ","
                           "\"total_energy_sold\":" +
                           String(totalEnergySold, 1) +
                           ","
                           "\"total_grid_production\":" +
                           String(totalGridProd, 1) +
                           ","
                           "\"total_load_power\":" +
                           String(totalLoadPower) +
                           ","
                           "\"load_l1_power\":" +
                           String(loadL1Power) +
                           ","
                           "\"load_l2_power\":" +
                           String(loadL2Power) +
                           ","
                           "\"load_l3_power\":" +
                           String(loadL3Power) +
                           ","
                           "\"load_voltage_l1\":" +
                           String(loadVoltL1, 2) +
                           "," // Explicit 2 decimal precision format
                           "\"load_voltage_l2\":" +
                           String(loadVoltL2, 2) +
                           "," // Explicit 2 decimal precision format
                           "\"load_voltage_l3\":" +
                           String(loadVoltL3, 2) +
                           "," // Explicit 2 decimal precision format
                           "\"daily_load_consumption\":" +
                           String(dailyLoadCons, 1) +
                           ","
                           "\"total_load_consumption\":" +
                           String(totalLoadCons, 1) +
                           ","
                           "\"inverter_l1_power\":" +
                           String(invL1Power) +
                           ","
                           "\"inverter_l2_power\":" +
                           String(invL2Power) +
                           ","
                           "\"inverter_l3_power\":" +
                           String(invL3Power) +
                           ","
                           "\"dc_temperature\":" +
                           String(dcTemp, 1) +
                           ","
                           "\"ac_temperature\":" +
                           String(acTemp, 1) + "}";

      MqttClient.publish(MQTT_STATE_TOPIC, jsonPayload.c_str());
      logPrintln("\n[SUCCESS] Chunked Modbus Payload with explicit float "
                 "precision dispatched.");
    }
  }
}
