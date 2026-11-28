#ifndef CONFIG_H
#define CONFIG_H

#include <Arduino.h>

// ============================================================================
// HARDWARE PIN CONFIGURATION (ESP32-C3)
// ============================================================================
#define MODBUS_RTS_PIN 5 // MAX485 RE/DE combined (Direction Control)
#define MODBUS_RX_PIN 6  // MAX485 RO (Receiver Output)
#define MODBUS_TX_PIN 7  // MAX485 DI (Driver Input)

// ============================================================================
// NETWORK CONFIGURATION
// ============================================================================
const char *const WIFI_SSID = "cls-router";
const char *const WIFI_PASSWORD = "***REMOVED***";

#define TELNET_PORT 23
#define OTA_HOSTNAME "deye-esp32c3-hub"
// #define OTA_PASSWORD  "admin_password" // Uncomment if security is needed

// ============================================================================
// MQTT BROKER CONFIGURATION (192.168.100.60:1883)
// ============================================================================
const char *const MQTT_SERVER = "192.168.100.60";
#define MQTT_PORT 1883

// Deoarece nu ai utilizator și parolă, le definim ca stringuri goale ""
const char *const MQTT_USER = "";
const char *const MQTT_PASSWORD = "";

#define MQTT_STATE_TOPIC "deye_hub/solar/state"
#define MQTT_AVAILABILITY_TOPIC "deye_hub/solar/availability"

#endif // CONFIG_H
