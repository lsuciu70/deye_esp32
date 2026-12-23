#pragma once

#include <Arduino.h>
#include <WebServer.h>
#include <WiFi.h>

// LsuWifi - WiFi connection manager for ESP32 (Arduino / PlatformIO).
//
// On boot it scans for networks, and tries the saved external networks that
// are in range in priority order (their order in the list, editable in the
// web UI), each up to LSUWIFI_ATTEMPTS times. Each network uses DHCP, or an
// optional static IP set for it in the web UI.
// If none connects (or none is saved) it starts its own access point at
// 10.10.10.10. A web UI on LSUWIFI_HTTP_PORT (under /wifi) edits the AP settings and
// the list of external networks; everything is persisted in NVS.
//
// After boot, loop() keeps the choice up to date, so a board that moves
// (e.g. in a car, from the home network to a phone hotspot) follows along:
// - connected network lost for LSUWIFI_RESCAN_AFTER_MS: scan again and try
//   the saved networks in range (one attempt each), else start the AP;
// - in AP mode, every LSUWIFI_AP_RESCAN_MS: if a saved network is in range,
//   leave the AP and connect to it. Skipped while a client is on the AP.
// While connected it stays on its network, even if one with a higher
// priority comes into range.
// These scans and connection attempts block loop() for a few seconds.
//
// Usage:
//   LsuWifi.begin();          // in setup(), blocks until connected or AP up
//   LsuWifi.loop();           // in loop()
//   LsuWifi.server().on(...)  // optional: add your own routes on port 80

#ifndef LSUWIFI_MAX_NETWORKS
#define LSUWIFI_MAX_NETWORKS 10
#endif
#ifndef LSUWIFI_ATTEMPTS
#define LSUWIFI_ATTEMPTS 3
#endif
#ifndef LSUWIFI_CONNECT_TIMEOUT_MS
#define LSUWIFI_CONNECT_TIMEOUT_MS 10000
#endif
#ifndef LSUWIFI_DEFAULT_AP_SSID
#define LSUWIFI_DEFAULT_AP_SSID "lsu-esp32"
#endif
// Hostname on the external network; not defined = "lsuwifi-XXXX" (MAC).
// #define LSUWIFI_HOSTNAME "my-board"
#ifndef LSUWIFI_DEFAULT_AP_PASSWORD
#define LSUWIFI_DEFAULT_AP_PASSWORD "12345678"
#endif
// 0 disables the corresponding check.
#ifndef LSUWIFI_RESCAN_AFTER_MS
#define LSUWIFI_RESCAN_AFTER_MS 20000
#endif
#ifndef LSUWIFI_AP_RESCAN_MS
#define LSUWIFI_AP_RESCAN_MS 60000
#endif
// Change when the app already runs another web server on port 80.
#ifndef LSUWIFI_HTTP_PORT
#define LSUWIFI_HTTP_PORT 80
#endif

struct LsuWifiNetwork {
  String ssid;
  String password;
  // Optional static IP on this network; ip 0.0.0.0 = DHCP. When set, it is
  // used instead of DHCP (it wins over a DHCP reservation in the router).
  IPAddress ip;
  IPAddress gateway;
  IPAddress mask;
  IPAddress dns;
  bool isStatic() const { return (uint32_t)ip != 0; }
};

class LsuWifiClass {
 public:
  // Connects (or starts the AP) and starts the web server.
  void begin();
  // Must be called often from loop(): serves HTTP requests and follows
  // network changes (see above).
  void loop();

  bool isConnected() const { return !_apMode && WiFi.status() == WL_CONNECTED; }
  // SSID of the external network in use; empty in AP mode.
  String ssid() const { return _apMode ? String() : _connectedSsid; }
  bool isApMode() const { return _apMode; }
  IPAddress ip() const { return _apMode ? WiFi.softAPIP() : WiFi.localIP(); }

  // The library's web server (port 80); add your own routes after begin().
  WebServer& server() { return _server; }

  // Call before begin() to stop "/" from redirecting to the /wifi page.
  void setRootRedirect(bool enabled) { _rootRedirect = enabled; }

  // Navigation (trusted HTML) shown above the title of the /wifi page, instead
  // of the setAppLink() link.
  void setNav(const String& html) { _navHtml = html; }

  // Call before begin() when the app has its own web UI: the /wifi page then
  // shows a link back to it. A link to "/" also turns off the root redirect.
  // On a non-80 LSUWIFI_HTTP_PORT a path like "/" points to port 80.
  void setAppLink(const String& href, const String& label = "Back to app") {
    _appHref = href;
    _appLabel = label;
    if (href == "/") _rootRedirect = false;
  }

 private:
  void load();
  void saveAp();
  void saveNetworks();
  bool connectToKnown(int attempts);
  bool knownInRange();
  int priorityOf(const String& ssid) const;
  void checkConnection();
  bool tryConnect(const LsuWifiNetwork& net, int32_t channel, const uint8_t* bssid, int attempts);
  void startAp();
  void setupRoutes();

  void handlePage();
  void handleSaveAp();
  void handleSaveNetwork();
  void handleDeleteNetwork();
  void handleMoveUp();
  void handleRestart();
  void handleReset();
  void handleStatus();
  String appHref();
  void redirectWithMessage(const String& msg);

  WebServer _server{LSUWIFI_HTTP_PORT};
  bool _apMode = false;
  bool _rootRedirect = true;
  String _appHref;
  String _appLabel;
  String _navHtml;
  bool _restartPending = false;
  uint32_t _restartAt = 0;
  uint32_t _lostAt = 0;     // millis() when the connection dropped, 0 = connected
  uint32_t _lastApScan = 0;

  String _apSsid;
  String _apPassword;
  LsuWifiNetwork _networks[LSUWIFI_MAX_NETWORKS];
  int _count = 0;
  String _connectedSsid;
  bool _connectedStatic = false;
  String _flash;  // one-shot message shown on the next page load
  String _seenSsids[20];  // networks seen at the boot scan, offered in the UI
  int _seenCount = 0;
};

extern LsuWifiClass LsuWifi;
