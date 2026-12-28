#ifndef CONFIG_H
#define CONFIG_H

#include <Arduino.h>

// Shown on the /update page; raise it for every release
#define FW_VERSION "1.4.0-beta1"

// ============================================================================
// HARDWARE PIN CONFIGURATION (ESP32-C3)
// ============================================================================
#define MODBUS_RTS_PIN 5 // MAX485 RE/DE combined (Direction Control)
#define MODBUS_RX_PIN 6  // MAX485 RO (Receiver Output)
#define MODBUS_TX_PIN 7  // MAX485 DI (Driver Input)

// ============================================================================
// NETWORK CONFIGURATION
// ============================================================================
// WiFi networks are managed by LsuWifi (web UI at /wifi, stored in NVS).

#define TELNET_PORT 23
#define OTA_HOSTNAME LSUWIFI_HOSTNAME // set in platformio.ini
// #define OTA_PASSWORD  "admin_password" // Uncomment if security is needed

// ============================================================================
// MQTT
// ============================================================================
// Broker host/port/user/password and the base topic are set on the /mqtt web
// page (stored in NVS). With no host configured, nothing is sent.
// Topics used: <base>/state and <base>/availability.
#define MQTT_DEFAULT_BASE_TOPIC "deye_hub/solar"

#endif // CONFIG_H
