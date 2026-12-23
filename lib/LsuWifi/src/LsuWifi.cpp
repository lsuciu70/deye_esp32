#include "LsuWifi.h"

#include <Preferences.h>
#include <esp_mac.h>

LsuWifiClass LsuWifi;

static const char* NVS_NAMESPACE = "lsuwifi";
static const IPAddress AP_IP(10, 10, 10, 10);
static const IPAddress AP_MASK(255, 255, 255, 0);

#define LOG(fmt, ...) Serial.printf("[LsuWifi] " fmt "\n", ##__VA_ARGS__)

// Last two MAC bytes, so several boards get distinct default names.
static String macSuffix() {
  uint8_t mac[6];
  esp_read_mac(mac, ESP_MAC_WIFI_STA);  // works before WiFi is started
  char buf[5];
  snprintf(buf, sizeof(buf), "%02X%02X", mac[4], mac[5]);
  return buf;
}

// Station MAC, the one the router sees (for DHCP reservations). Read from
// eFuse so it's also right in AP mode, where the AP uses a different MAC.
static String staMac() {
  uint8_t m[6];
  esp_read_mac(m, ESP_MAC_WIFI_STA);
  char buf[18];
  snprintf(buf, sizeof(buf), "%02X:%02X:%02X:%02X:%02X:%02X", m[0], m[1], m[2], m[3], m[4], m[5]);
  return buf;
}

static String htmlEscape(const String& s) {
  String out;
  out.reserve(s.length());
  for (char c : s) {
    switch (c) {
      case '&': out += "&amp;"; break;
      case '<': out += "&lt;"; break;
      case '>': out += "&gt;"; break;
      case '"': out += "&quot;"; break;
      case '\'': out += "&#39;"; break;
      default: out += c;
    }
  }
  return out;
}

static bool validSsid(const String& s) { return s.length() >= 1 && s.length() <= 32; }
// WPA2 needs 8..63 chars; an empty password means an open network.
static bool validPassword(const String& p) {
  return p.length() == 0 || (p.length() >= 8 && p.length() <= 63);
}

// Empty -> 0.0.0.0; false if not a valid address.
static bool parseIp(const String& s, IPAddress& out) {
  out = IPAddress();
  return s.isEmpty() || out.fromString(s);
}

// For the form fields: 0.0.0.0 shows as empty.
static String ipField(const IPAddress& ip) { return (uint32_t)ip ? ip.toString() : String(); }

// Netmask with contiguous ones, like 255.255.255.0.
static bool validMask(const IPAddress& m) {
  uint32_t v = ((uint32_t)m[0] << 24) | ((uint32_t)m[1] << 16) | ((uint32_t)m[2] << 8) | m[3];
  uint32_t inv = ~v;
  return v != 0 && (inv & (inv + 1)) == 0;
}

// ---------------------------------------------------------------- lifecycle

void LsuWifiClass::begin() {
  WiFi.persistent(false);  // credentials live in our own NVS namespace only
  // must precede mode()
#ifdef LSUWIFI_HOSTNAME
  WiFi.setHostname(LSUWIFI_HOSTNAME);
#else
  WiFi.setHostname(("lsuwifi-" + macSuffix()).c_str());
#endif
  WiFi.mode(WIFI_STA);
  load();
  LOG("MAC %s", staMac().c_str());

  if (!connectToKnown(LSUWIFI_ATTEMPTS)) startAp();

  setupRoutes();
  _server.begin();
  String port = LSUWIFI_HTTP_PORT == 80 ? "" : ":" + String(LSUWIFI_HTTP_PORT);
  LOG("web UI: http://%s%s/wifi", ip().toString().c_str(), port.c_str());
}

void LsuWifiClass::loop() {
  _server.handleClient();
  // Delay the restart a little so the browser gets the response first.
  if (_restartPending && (int32_t)(millis() - _restartAt) >= 0) ESP.restart();
  checkConnection();
}

// Follows the board when it moves between networks (see LsuWifi.h).
void LsuWifiClass::checkConnection() {
  uint32_t now = millis();
  if (!_apMode) {
    if (WiFi.status() == WL_CONNECTED) {
      if (_lostAt) LOG("'%s' is back", _connectedSsid.c_str());
      _lostAt = 0;
      return;
    }
    if (_lostAt == 0) {
      _lostAt = now ? now : 1;
      LOG("lost '%s', waiting for it to come back", _connectedSsid.c_str());
      return;
    }
    if (LSUWIFI_RESCAN_AFTER_MS == 0 || now - _lostAt < LSUWIFI_RESCAN_AFTER_MS) return;
    LOG("still disconnected, looking for saved networks");
    _lostAt = 0;
    WiFi.disconnect();
    if (!connectToKnown(1)) startAp();
    return;
  }

  if (LSUWIFI_AP_RESCAN_MS == 0 || _count == 0 || now - _lastApScan < LSUWIFI_AP_RESCAN_MS) return;
  _lastApScan = now;
  if (WiFi.softAPgetStationNum() > 0) return;  // don't disturb someone using the AP
  if (!knownInRange()) return;
  LOG("saved network in range, leaving AP mode");
  _apMode = false;
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  if (!connectToKnown(1)) startAp();
}

// AP mode: scans without stopping the AP; true if a saved network is visible.
bool LsuWifiClass::knownInRange() {
  WiFi.mode(WIFI_AP_STA);  // scanning needs the station interface
  int n = WiFi.scanNetworks();
  bool found = false;
  for (int i = 0; i < n && !found; i++) found = priorityOf(WiFi.SSID(i)) >= 0;
  WiFi.scanDelete();
  if (!found) WiFi.mode(WIFI_AP);
  return found;
}

// Index in the list (0 = highest priority), or -1 if not saved.
int LsuWifiClass::priorityOf(const String& ssid) const {
  for (int k = 0; k < _count; k++)
    if (_networks[k].ssid == ssid) return k;
  return -1;
}

// ------------------------------------------------------------------ storage

void LsuWifiClass::load() {
  Preferences p;
  p.begin(NVS_NAMESPACE, false);  // read-write so a fresh board creates it
  // isKey() first: getString() on a missing key logs an error in the core.
  _apSsid = p.isKey("ap_ssid") ? p.getString("ap_ssid") : LSUWIFI_DEFAULT_AP_SSID;
  _apPassword = p.isKey("ap_pass") ? p.getString("ap_pass") : LSUWIFI_DEFAULT_AP_PASSWORD;
  _count = min((int)p.getUChar("count", 0), LSUWIFI_MAX_NETWORKS);
  for (int i = 0; i < _count; i++) {
    _networks[i].ssid = p.getString(("s" + String(i)).c_str(), "");
    _networks[i].password = p.getString(("p" + String(i)).c_str(), "");
    // Static IP keys exist only for networks that have one (missing = DHCP).
    _networks[i].ip = IPAddress(p.getUInt(("i" + String(i)).c_str(), 0));
    _networks[i].gateway = IPAddress(p.getUInt(("g" + String(i)).c_str(), 0));
    _networks[i].mask = IPAddress(p.getUInt(("m" + String(i)).c_str(), 0));
    _networks[i].dns = IPAddress(p.getUInt(("d" + String(i)).c_str(), 0));
  }
  p.end();
  LOG("loaded AP '%s', %d saved network(s)", _apSsid.c_str(), _count);
}

void LsuWifiClass::saveAp() {
  Preferences p;
  p.begin(NVS_NAMESPACE, false);
  p.putString("ap_ssid", _apSsid);
  p.putString("ap_pass", _apPassword);
  p.end();
}

void LsuWifiClass::saveNetworks() {
  Preferences p;
  p.begin(NVS_NAMESPACE, false);
  // Drop the keys of slots that are no longer used (after a delete), and the
  // static IP keys of networks that use DHCP.
  for (int i = 0; i < LSUWIFI_MAX_NETWORKS; i++) {
    String n(i);
    if (i < _count && _networks[i].isStatic()) continue;
    if (i >= _count) {
      p.remove(("s" + n).c_str());
      p.remove(("p" + n).c_str());
    }
    p.remove(("i" + n).c_str());
    p.remove(("g" + n).c_str());
    p.remove(("m" + n).c_str());
    p.remove(("d" + n).c_str());
  }
  for (int i = 0; i < _count; i++) {
    const LsuWifiNetwork& net = _networks[i];
    String n(i);
    p.putString(("s" + n).c_str(), net.ssid);
    p.putString(("p" + n).c_str(), net.password);
    if (net.isStatic()) {
      p.putUInt(("i" + n).c_str(), (uint32_t)net.ip);
      p.putUInt(("g" + n).c_str(), (uint32_t)net.gateway);
      p.putUInt(("m" + n).c_str(), (uint32_t)net.mask);
      p.putUInt(("d" + n).c_str(), (uint32_t)net.dns);
    }
  }
  p.putUChar("count", _count);
  p.end();
}

// --------------------------------------------------------------- connecting

bool LsuWifiClass::connectToKnown(int attempts) {
  LOG("scanning...");
  int n = WiFi.scanNetworks();
  if (n < 0) n = 0;

  // Scan results are not guaranteed to be ordered; sort indices by RSSI.
  int order[n];
  for (int i = 0; i < n; i++) order[i] = i;
  for (int i = 1; i < n; i++) {
    int k = order[i], j = i - 1;
    while (j >= 0 && WiFi.RSSI(order[j]) < WiFi.RSSI(k)) {
      order[j + 1] = order[j];
      j--;
    }
    order[j + 1] = k;
  }

  _seenCount = 0;
  for (int i = 0; i < n && _seenCount < (int)(sizeof(_seenSsids) / sizeof(_seenSsids[0])); i++) {
    String s = WiFi.SSID(order[i]);
    bool dup = s.isEmpty();
    for (int j = 0; j < _seenCount && !dup; j++) dup = (_seenSsids[j] == s);
    if (!dup) _seenSsids[_seenCount++] = s;
  }
  LOG("found %d network(s)", n);

  // Try the saved networks in priority order; for each, use its strongest
  // visible BSSID (order[] is strongest first).
  bool ok = false;
  for (int k = 0; k < _count && !ok; k++) {
    for (int i = 0; i < n; i++) {
      int idx = order[i];
      if (WiFi.SSID(idx) != _networks[k].ssid) continue;
      LOG("trying '%s' (priority %d, RSSI %d)", _networks[k].ssid.c_str(), k + 1, WiFi.RSSI(idx));
      uint8_t bssid[6];
      memcpy(bssid, WiFi.BSSID(idx), 6);
      ok = tryConnect(_networks[k], WiFi.channel(idx), bssid, attempts);
      break;
    }
  }
  WiFi.scanDelete();
  return ok;
}

bool LsuWifiClass::tryConnect(const LsuWifiNetwork& net, int32_t channel, const uint8_t* bssid,
                              int attempts) {
  // Set every time: a static IP from a previously tried network would stick.
  if (net.isStatic()) {
    WiFi.config(net.ip, net.gateway, net.mask, net.dns);
  } else {
    WiFi.config(IPAddress(), IPAddress(), IPAddress());  // all zero = DHCP
  }
  for (int attempt = 1; attempt <= attempts; attempt++) {
    WiFi.begin(net.ssid.c_str(), net.password.c_str(), channel, bssid);
    uint32_t start = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - start < LSUWIFI_CONNECT_TIMEOUT_MS) {
      delay(100);
    }
    if (WiFi.status() == WL_CONNECTED) {
      _connectedSsid = net.ssid;
      _connectedStatic = net.isStatic();
      WiFi.setAutoReconnect(true);
      LOG("connected to '%s', IP %s (%s)", net.ssid.c_str(), WiFi.localIP().toString().c_str(),
          _connectedStatic ? "static" : "DHCP");
      return true;
    }
    LOG("  attempt %d/%d failed", attempt, attempts);
    WiFi.disconnect();
    delay(200);
  }
  return false;
}

void LsuWifiClass::startAp() {
  _apMode = true;
  _lastApScan = millis();
  WiFi.disconnect(true);
  WiFi.mode(WIFI_AP);
  WiFi.softAPConfig(AP_IP, AP_IP, AP_MASK);
  WiFi.softAP(_apSsid.c_str(), _apPassword.c_str());
  LOG("AP mode: SSID '%s', IP %s", _apSsid.c_str(), WiFi.softAPIP().toString().c_str());
}

// ------------------------------------------------------------------ web UI

void LsuWifiClass::setupRoutes() {
  _server.on("/wifi", HTTP_GET, [this] { handlePage(); });
  _server.on("/wifi/ap", HTTP_POST, [this] { handleSaveAp(); });
  _server.on("/wifi/net", HTTP_POST, [this] { handleSaveNetwork(); });
  _server.on("/wifi/del", HTTP_POST, [this] { handleDeleteNetwork(); });
  _server.on("/wifi/up", HTTP_POST, [this] { handleMoveUp(); });
  _server.on("/wifi/restart", HTTP_POST, [this] { handleRestart(); });
  _server.on("/wifi/reset", HTTP_POST, [this] { handleReset(); });
  _server.on("/wifi/status", HTTP_GET, [this] { handleStatus(); });
  if (_rootRedirect) {
    _server.on("/", HTTP_GET, [this] {
      _server.sendHeader("Location", "/wifi");
      _server.send(302);
    });
  }
}

void LsuWifiClass::redirectWithMessage(const String& msg) {
  _flash = msg;
  _server.sendHeader("Location", "/wifi");
  _server.send(303);
}

static const char PAGE_HEAD[] PROGMEM = R"(<!doctype html><html><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>Deye Hub</title>
<style>
:root{color-scheme:light dark;--bg:#f4f5f7;--card:#fff;--text:#1c1e21;--muted:#6b7280;
--border:#e3e5e8;--accent:#2563eb;--bad:#dc2626}
@media (prefers-color-scheme:dark){:root{--bg:#111315;--card:#1b1e21;--text:#e8eaed;--muted:#9aa0a6;
--border:#2c3035;--accent:#60a5fa;--bad:#f87171}}
body{font-family:system-ui,-apple-system,"Segoe UI",Roboto,sans-serif;max-width:480px;box-sizing:border-box;margin:0 auto;padding:18px;background:var(--bg);color:var(--text)}
nav a{text-decoration:none;font-size:.9rem;margin-right:12px}
h1{font-size:1.15rem;font-weight:600;margin:0 0 4px}h2{font-size:1.05em;margin-top:1.5em}a{color:var(--accent)}
.box{background:var(--card);border:1px solid var(--border);border-radius:14px;padding:16px;margin:12px 0;font-size:.9rem}
.box>b{font-size:1rem}form{margin:12px 0 0}
input{display:block;width:100%;box-sizing:border-box;padding:8px;margin:4px 0 12px;font-size:1rem;background:var(--bg);color:var(--text);border:1px solid var(--border);border-radius:8px}
button{width:100%;padding:10px;font-size:1rem;border:0;border-radius:10px;background:var(--accent);color:#fff;cursor:pointer}
.del{background:var(--bad)}
.up{display:inline;margin-left:8px}.up button{width:auto;padding:4px 12px;font-size:.9rem;background:var(--bg);color:var(--text);border:1px solid var(--border)}
.msg{border:1px solid var(--accent);padding:8px 12px;border-radius:8px;margin:12px 0;font-size:.9rem}
small{color:var(--muted)}.app{float:right;font-size:.6em;font-weight:normal}
details{margin:0 0 12px}summary{cursor:pointer;margin-bottom:4px}
</style></head><body>)";

// Collapsible static IP fields of a network form, open when one is set.
static String staticIpFields(const LsuWifiNetwork& net) {
  String h = net.isStatic() ? "<details open>" : "<details>";
  h += "<summary>Static IP <small>(optional)</small></summary>"
       "<small>Empty IP = DHCP. Pick an IP outside the router's DHCP range.</small><br>"
       "IP<input name=ip placeholder=192.168.1.50 value=\"" + ipField(net.ip) + "\">"
       "Gateway<input name=gw placeholder=192.168.1.1 value=\"" + ipField(net.gateway) + "\">"
       "Mask <small>(empty = 255.255.255.0)</small>"
       "<input name=mask placeholder=255.255.255.0 value=\"" + ipField(net.mask) + "\">"
       "DNS <small>(empty = gateway)</small>"
       "<input name=dns value=\"" + ipField(net.dns) + "\"></details>";
  return h;
}

void LsuWifiClass::handlePage() {
  String h;
  h.reserve(4096);
  h += FPSTR(PAGE_HEAD);
  h += _navHtml;
  h += "<h1>WiFi setup";
  if (_appHref.length() && _navHtml.isEmpty())
    h += "<a class=app href=\"" + htmlEscape(appHref()) + "\">&larr; " + htmlEscape(_appLabel) + "</a>";
  h += "</h1>";

  if (_flash.length()) {
    h += "<div class=msg>" + htmlEscape(_flash) + "</div>";
    _flash = "";
  }

  h += "<div class=box>";
  if (_apMode) {
    h += "Mode: <b>Access Point</b> &ndash; " + htmlEscape(_apSsid) + " @ " +
         WiFi.softAPIP().toString();
  } else {
    h += "Mode: <b>Connected</b> to " + htmlEscape(_connectedSsid) + " &ndash; IP " +
         WiFi.localIP().toString() + (_connectedStatic ? " (static)" : " (DHCP)") + ", RSSI " +
         String(WiFi.RSSI()) + " dBm";
  }
  h += "<br>MAC: <b>" + staMac() + "</b> <small>(for a DHCP reservation)</small>";
  h += "<form method=post action=/wifi/restart>"
       "<button>Restart</button> <small>needed for changes to take effect</small></form></div>";

  // Networks seen at boot, offered as suggestions in the SSID fields.
  h += "<datalist id=seen>";
  for (int i = 0; i < _seenCount; i++) h += "<option value=\"" + htmlEscape(_seenSsids[i]) + "\">";
  h += "</datalist>";

  h += "<h2>External networks</h2><small>In priority order: the first one in range wins, "
       "at boot and whenever the connection is lost.</small>";
  for (int i = 0; i < _count; i++) {
    h += "<div class=box><b>Priority " + String(i + 1) + "</b>";
    if (i > 0)
      h += "<form method=post action=/wifi/up class=up>"
           "<input type=hidden name=i value=" + String(i) + "><button>&uarr; Up</button></form>";
    h += "<form method=post action=/wifi/net>"
         "<input type=hidden name=i value=" + String(i) + ">"
         "SSID<input name=ssid list=seen maxlength=32 value=\"" + htmlEscape(_networks[i].ssid) + "\">"
         "Password <small>(empty = unchanged)</small>"
         "<input name=pass type=password maxlength=63>" +
         staticIpFields(_networks[i]) +
         "<button>Save</button></form>"
         "<form method=post action=/wifi/del onsubmit=\"return confirm('Delete this network?')\">"
         "<input type=hidden name=i value=" + String(i) + ">"
         "<button class=del>Delete</button></form></div>";
  }
  if (_count < LSUWIFI_MAX_NETWORKS) {
    h += "<div class=box><b>Add network</b><form method=post action=/wifi/net>"
         "<input type=hidden name=i value=-1>"
         "SSID<input name=ssid list=seen maxlength=32 required>"
         "Password <small>(empty for open network)</small>"
         "<input name=pass type=password maxlength=63>" +
         staticIpFields(LsuWifiNetwork()) +
         "<button>Add</button></form></div>";
  }

  h += "<h2>Own access point</h2><div class=box><small>Used when no external network connects. "
       "IP 10.10.10.10</small><form method=post action=/wifi/ap>"
       "SSID<input name=ssid maxlength=32 required value=\"" + htmlEscape(_apSsid) + "\">"
       "Password <small>(min 8 chars, empty = unchanged)</small>"
       "<input name=pass type=password maxlength=63>"
       "<button>Save</button></form></div>";

  h += "<h2>Reset</h2><div class=box><small>Deletes all saved networks and the AP settings, "
       "then restarts. The board comes up as the default AP '" LSUWIFI_DEFAULT_AP_SSID
       "' at 10.10.10.10.</small>"
       "<form method=post action=/wifi/reset onsubmit=\"return confirm('Delete ALL WiFi "
       "settings and restart? The board will leave this network and start its default "
       "access point.')\"><button class=del>Reset WiFi</button></form></div>";

  h += "</body></html>";
  _server.send(200, "text/html; charset=utf-8", h);
}

void LsuWifiClass::handleSaveAp() {
  String ssid = _server.arg("ssid");
  String pass = _server.arg("pass");
  if (!validSsid(ssid)) return redirectWithMessage("AP SSID must be 1-32 characters.");
  if (pass.length() && (pass.length() < 8 || pass.length() > 63))
    return redirectWithMessage("AP password must be 8-63 characters.");
  _apSsid = ssid;
  if (pass.length()) _apPassword = pass;
  saveAp();
  LOG("AP settings saved: '%s'", _apSsid.c_str());
  redirectWithMessage("AP settings saved. Restart to apply.");
}

void LsuWifiClass::handleSaveNetwork() {
  int i = _server.arg("i").toInt();
  String ssid = _server.arg("ssid");
  String pass = _server.arg("pass");
  bool adding = (i == -1);
  if (!adding && (i < 0 || i >= _count)) return redirectWithMessage("Invalid network.");
  if (!validSsid(ssid)) return redirectWithMessage("SSID must be 1-32 characters.");
  if (!validPassword(pass)) return redirectWithMessage("Password must be 8-63 characters, or empty.");
  for (int k = 0; k < _count; k++) {
    if (k != i && _networks[k].ssid == ssid)
      return redirectWithMessage("Network '" + ssid + "' already exists.");
  }

  // Static IP: empty IP = DHCP (the other fields are then ignored).
  IPAddress ip, gw, mask, dns;
  if (!parseIp(_server.arg("ip"), ip) || !parseIp(_server.arg("gw"), gw) ||
      !parseIp(_server.arg("mask"), mask) || !parseIp(_server.arg("dns"), dns))
    return redirectWithMessage("Invalid IP address.");
  if ((uint32_t)ip) {
    if (!(uint32_t)mask) mask = IPAddress(255, 255, 255, 0);
    if (!(uint32_t)gw) return redirectWithMessage("A static IP needs a gateway.");
    if (!validMask(mask)) return redirectWithMessage("Invalid mask.");
    // Masked as stored (raw bytes), so byte order does not matter here.
    uint32_t m = mask, a = ip, g = gw;
    if ((a & m) != (g & m)) return redirectWithMessage("IP and gateway must be in the same subnet.");
    if (a == g) return redirectWithMessage("IP and gateway must differ.");
    if ((a & ~m) == 0 || (a & ~m) == ~m)
      return redirectWithMessage("IP can't be the network or broadcast address.");
    if (!(uint32_t)dns) dns = gw;
  } else {
    gw = mask = dns = IPAddress();
  }

  if (adding) {
    if (_count >= LSUWIFI_MAX_NETWORKS) return redirectWithMessage("Network list is full.");
    i = _count++;
    _networks[i].password = pass;
  } else if (pass.length()) {
    _networks[i].password = pass;
  }
  _networks[i].ssid = ssid;
  _networks[i].ip = ip;
  _networks[i].gateway = gw;
  _networks[i].mask = mask;
  _networks[i].dns = dns;
  saveNetworks();
  LOG("network %s: '%s', %s", adding ? "added" : "updated", ssid.c_str(),
      (uint32_t)ip ? ("static IP " + ip.toString()).c_str() : "DHCP");
  redirectWithMessage("Network '" + ssid + "' saved. Restart to use it.");
}

void LsuWifiClass::handleMoveUp() {
  int i = _server.arg("i").toInt();
  if (i < 1 || i >= _count) return redirectWithMessage("Invalid network.");
  LsuWifiNetwork t = _networks[i - 1];
  _networks[i - 1] = _networks[i];
  _networks[i] = t;
  saveNetworks();
  LOG("network '%s' moved to priority %d", _networks[i - 1].ssid.c_str(), i);
  redirectWithMessage("'" + _networks[i - 1].ssid + "' is now priority " + String(i) + ".");
}

void LsuWifiClass::handleDeleteNetwork() {
  int i = _server.arg("i").toInt();
  if (i < 0 || i >= _count) return redirectWithMessage("Invalid network.");
  String ssid = _networks[i].ssid;
  for (int k = i; k < _count - 1; k++) _networks[k] = _networks[k + 1];
  _count--;
  _networks[_count] = LsuWifiNetwork();
  saveNetworks();
  LOG("network deleted: '%s'", ssid.c_str());
  redirectWithMessage("Network '" + ssid + "' deleted.");
}

// The app's UI lives on port 80; when this server is on another port, a
// relative link would stay on our port, so make it absolute.
String LsuWifiClass::appHref() {
  if (LSUWIFI_HTTP_PORT == 80 || !_appHref.startsWith("/")) return _appHref;
  String host = _server.hostHeader();
  int colon = host.indexOf(':');
  if (colon >= 0) host = host.substring(0, colon);
  return "http://" + host + _appHref;
}

// Small JSON for app UIs that want to show the WiFi state in their own page.
void LsuWifiClass::handleStatus() {
  String ssid = _apMode ? _apSsid : _connectedSsid;
  String j = "{\"mode\":\"";
  j += _apMode ? "ap" : "sta";
  j += "\",\"connected\":";
  j += isConnected() ? "true" : "false";
  j += ",\"ssid\":\"";
  for (char c : ssid) {
    if (c == '"' || c == '\\') j += '\\';
    if ((uint8_t)c >= 0x20) j += c;
  }
  j += "\",\"ip\":\"" + ip().toString() + "\",\"mac\":\"" + staMac() + "\"";
  if (!_apMode) {
    j += ",\"rssi\":" + String(WiFi.RSSI());
    j += ",\"static\":";
    j += _connectedStatic ? "true" : "false";
  }
  j += "}";
  _server.send(200, "application/json", j);
}

// Forgets everything stored in NVS (networks and AP) and restarts.
void LsuWifiClass::handleReset() {
  Preferences p;
  p.begin(NVS_NAMESPACE, false);
  p.clear();
  p.end();
  LOG("all WiFi settings deleted, restarting");
  _server.send(200, "text/html; charset=utf-8",
               "<!doctype html><meta name=viewport content='width=device-width'><meta name=color-scheme content='light dark'>"
               "<body style='font-family:sans-serif'>WiFi settings deleted, restarting&hellip; "
               "Connect to the access point '" LSUWIFI_DEFAULT_AP_SSID "' and open "
               "http://10.10.10.10/wifi</body>");
  _restartPending = true;
  _restartAt = millis() + 500;
}

void LsuWifiClass::handleRestart() {
  _server.send(200, "text/html; charset=utf-8",
               "<!doctype html><meta name=viewport content='width=device-width'><meta name=color-scheme content='light dark'>"
               "<body style='font-family:sans-serif'>Restarting&hellip; "
               "<a href=/wifi>back</a> (the IP may change)</body>");
  LOG("restart requested");
  _restartPending = true;
  _restartAt = millis() + 500;
}
