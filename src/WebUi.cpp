#include "WebUi.h"
#include "EvseClient.h"
#include "EvseManager.h"
#include "config_evse.h"
#include "Logger.h"
#include "NetworkManager.h"
#include "config.h"
#include "web_page.h"
#include <LsuWifi.h>
#include <Update.h>

// Shared with LsuWifi, which owns /wifi and the server itself
#define HttpServer LsuWifi.server()

static void handleRoot() {
  HttpServer.sendHeader("Cache-Control", "no-cache");
  HttpServer.send_P(200, "text/html; charset=utf-8", WEB_PAGE_HTML);
}

static void handleState() {
  const char *state = NetworkManager::lastStateJson();
  String body;
  body.reserve(strlen(state) + 800);
  body += "{\"online\":";
  body += NetworkManager::isInverterOnline() ? "true" : "false";
  body += ",\"mqtt\":\"";
  body += NetworkManager::mqttStatus();
  body += "\",\"age_ms\":";
  // -1 = no complete reading since boot
  body += state[0] ? String(millis() - NetworkManager::lastStateMs()) : "-1";
  body += ",\"state\":";
  body += state[0] ? state : "null";
  body += ",\"evse\":";
  if (EvseClient::enabled()) {
    EvseData data;
    unsigned long age;
    bool hasData = EvseClient::lastData(data, age);
    body += "{\"online\":";
    body += EvseClient::online() ? "true" : "false";
    body += ",\"age_ms\":";
    body += hasData ? String(age) : "-1";
    body += ",\"profile\":\"";
    body += EvseManager::profileName();
    body += "\"";
    body += ",\"data\":";
    body += hasData ? EvseManager::stateJson() : "null";
    body += "}";
  } else {
    body += "null";
  }
  body += "}";
  HttpServer.sendHeader("Cache-Control", "no-store");
  HttpServer.send(200, "application/json", body);
}

static String htmlEscape(const String &in) {
  String out;
  out.reserve(in.length());
  for (char c : in) {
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

static void sendMqttPage(int code, const String &message, bool error) {
  MqttSettings s = NetworkManager::mqttSettings();
  const char *status = NetworkManager::mqttStatus();
  String html;
  html.reserve(3500);
  html += FPSTR(FORM_PAGE_HEAD);
  html += "<h1>MQTT broker</h1>";
  html += "<p class=\"state\">Status: <b>";
  html += status;
  html += "</b>";
  if (s.host.length())
    html += " &middot; " + htmlEscape(s.host) + ":" + String(s.port);
  html += "</p>";
  if (message.length())
    html += String("<p class=\"msg ") + (error ? "err" : "ok") + "\">" +
            htmlEscape(message) + "</p>";
  html += "<form method=\"post\" action=\"/mqtt\">"
          "<label>Host <small>(IP or name; empty = MQTT disabled)</small>"
          "<input name=\"host\" maxlength=\"64\" value=\"" +
          htmlEscape(s.host) +
          "\"></label>"
          "<label>Port<input name=\"port\" type=\"number\" min=\"1\" "
          "max=\"65535\" value=\"" +
          String(s.port) +
          "\"></label>"
          "<label>User <small>(optional)</small>"
          "<input name=\"user\" maxlength=\"64\" autocomplete=\"off\" value=\"" +
          htmlEscape(s.user) +
          "\"></label>"
          "<label>Password <small>(" +
          (s.hasPassword ? "saved; leave empty to keep it" : "none saved") +
          ")</small><input name=\"pass\" type=\"password\" maxlength=\"64\" "
          "autocomplete=\"new-password\"></label>";
  if (s.hasPassword)
    html += "<label class=\"check\"><input type=\"checkbox\" name=\"clear\" "
            "value=\"1\"> Clear saved password</label>";
  html += "<label>Base topic <small>(&lt;base&gt;/state, &lt;base&gt;/availability)"
          "</small><input name=\"base\" maxlength=\"96\" required value=\"" +
          htmlEscape(s.baseTopic) + "\"></label>";
  html += "<button>Save</button></form>";
  html += "<p class=\"state\">Changes apply immediately. Topics: " +
          htmlEscape(s.baseTopic) + "/state, " + htmlEscape(s.baseTopic) +
          "/availability; Home Assistant discovery prefix: homeassistant.</p>";
  html += FPSTR(MQTT_PAGE_TAIL);
  HttpServer.sendHeader("Cache-Control", "no-store");
  HttpServer.send(code, "text/html; charset=utf-8", html);
}

static void handleMqttPage() {
  String msg;
  if (HttpServer.hasArg("saved"))
    msg = "Saved.";
  else if (HttpServer.hasArg("reset"))
    msg = "MQTT settings deleted, MQTT disabled.";
  sendMqttPage(200, msg, false);
}

static void handleMqttReset() {
  NetworkManager::resetMqttSettings();
  HttpServer.sendHeader("Location", "/mqtt?reset=1");
  HttpServer.send(303);
}

// Base topic: no wildcards, no spaces/quotes (it goes into discovery JSON),
// no empty levels; leading/trailing '/' are dropped.
static bool cleanBaseTopic(String &base) {
  base.trim();
  while (base.startsWith("/"))
    base.remove(0, 1);
  while (base.endsWith("/"))
    base.remove(base.length() - 1);
  if (base.isEmpty() || base.length() > 96 || base.indexOf("//") >= 0)
    return false;
  for (char c : base)
    if (c == '+' || c == '#' || c == '"' || c == '\\' || c <= ' ')
      return false;
  return true;
}

static void handleMqttSave() {
  String host = HttpServer.arg("host");
  host.trim();
  String user = HttpServer.arg("user");
  user.trim();
  String pass = HttpServer.arg("pass");
  long port = HttpServer.arg("port").toInt();
  String base = HttpServer.arg("base");

  if (host.length() > 64 || host.indexOf(' ') >= 0)
    return sendMqttPage(400, "Invalid host.", true);
  if (port < 1 || port > 65535)
    return sendMqttPage(400, "Port must be 1-65535.", true);
  if (user.length() > 64 || pass.length() > 64)
    return sendMqttPage(400, "User and password are limited to 64 characters.",
                        true);
  if (!cleanBaseTopic(base))
    return sendMqttPage(400,
                        "Invalid base topic: 1-96 characters, no spaces, "
                        "quotes, '+', '#' or empty levels.",
                        true);

  String empty;
  const String *newPass = nullptr; // keep the saved one
  if (HttpServer.hasArg("clear"))
    newPass = &empty;
  else if (pass.length())
    newPass = &pass;

  NetworkManager::setMqttSettings(host, (uint16_t)port, user, newPass, base);
  HttpServer.sendHeader("Location", "/mqtt?saved=1");
  HttpServer.send(303);
}

static void sendEvsePage(int code, const String &message, bool error) {
  EvseSettings s = EvseClient::settings();
  String html;
  html.reserve(5000);
  html += FPSTR(FORM_PAGE_HEAD);
  html += "<h1>EV charger</h1><p class=\"state\">Status: <b>" +
          EvseClient::status() + "</b> &middot; Profile: <b>" +
          EvseManager::profileName() + "</b></p>";
  if (message.length())
    html += String("<p class=\"msg ") + (error ? "err" : "ok") + "\">" +
            htmlEscape(message) + "</p>";
  html += "<form method=\"post\" action=\"/evse\">"
          "<label>IP address <small>(empty = no charger)</small>"
          "<input name=\"host\" maxlength=\"15\" value=\"" +
          htmlEscape(s.host) +
          "\"></label>"
          "<label>Logger serial <small>(on the charger's own web page; not the "
          "charger's serial)</small>"
          "<input name=\"serial\" inputmode=\"numeric\" maxlength=\"10\" "
          "value=\"" +
          (s.loggerSerial ? String(s.loggerSerial) : String()) +
          "\"></label>"
          "<label>Maximum power, W <small>(" +
          String(EVSE_MIN_POWER_W) + "-" + String(EVSE_RATED_POWER_W) +
          "; what the car and the wiring can take)</small>"
          "<input name=\"max\" type=\"number\" required min=\"" +
          String(EVSE_MIN_POWER_W) + "\" max=\"" + String(EVSE_RATED_POWER_W) +
          "\" value=\"" + String(EvseManager::maxPower()) +
          "\"></label>"
          "<label>Local only: stop at house battery, % "
          "<small>(keep it above the battery levels set in the inverter)"
          "</small><input name=\"soc\" type=\"number\" required min=\"5\" "
          "max=\"95\" value=\"" +
          String(EvseManager::minSoc()) +
          "\"></label>"
          "<label>Stop: back to Free charging after, minutes"
          "<input name=\"stop\" type=\"number\" required min=\"1\" max=\"" +
          String(EVSE_MAX_STOP_MIN) + "\" value=\"" +
          String(EvseManager::stopMinutes()) +
          "\"></label><button>Save</button></form>"
          "<p class=\"state\">For the Deye SUN-EVSE22K01, on the same network. "
          "Give it a fixed IP in the router. The charging profile is chosen on "
          "the dashboard, under EV Charging, for one session at a time; the default is Free "
          "charging, at the maximum power above. Choose it before removing the "
          "charger here: the charger keeps the last limit, which may be 0.</p>"
          "<p class=\"state\"><a href=\"/evse/log\">Register changes</a></p></main></body></html>";
  HttpServer.sendHeader("Cache-Control", "no-store");
  HttpServer.send(code, "text/html; charset=utf-8", html);
}

static void handleEvsePage() {
  sendEvsePage(200, HttpServer.hasArg("saved") ? "Saved." : "", false);
}

static void handleEvseSave() {
  String host = HttpServer.arg("host");
  host.trim();
  String serialText = HttpServer.arg("serial");
  serialText.trim();

  uint64_t serial = 0;
  bool serialOk = serialText.length() <= 10;
  for (char c : serialText) {
    serialOk = serialOk && isDigit(c);
    serial = serial * 10 + (c - '0');
  }
  serialOk = serialOk && serial <= UINT32_MAX;

  IPAddress ip;
  if (host.length() && (!ip.fromString(host) || (uint32_t)ip == 0))
    return sendEvsePage(400, "Invalid IP address.", true);
  if (!serialOk || (host.length() && serial == 0))
    return sendEvsePage(400, "Invalid logger serial: digits only.", true);

  long maxPower = HttpServer.arg("max").toInt();
  if (maxPower < EVSE_MIN_POWER_W || maxPower > EVSE_RATED_POWER_W)
    return sendEvsePage(400,
                        "Maximum power must be " + String(EVSE_MIN_POWER_W) +
                            "-" + String(EVSE_RATED_POWER_W) + " W.",
                        true);
  long minSoc = HttpServer.arg("soc").toInt();
  if (minSoc < 5 || minSoc > 95)
    return sendEvsePage(400, "The battery level must be 5-95 %.", true);

  long stopMin = HttpServer.arg("stop").toInt();
  if (stopMin < 1 || stopMin > EVSE_MAX_STOP_MIN)
    return sendEvsePage(
        400, "Stop must last 1-" + String(EVSE_MAX_STOP_MIN) + " minutes.",
        true);

  EvseManager::setLimits(maxPower, minSoc, stopMin);
  EvseSettings old = EvseClient::settings();
  if (host != old.host || (uint32_t)serial != old.loggerSerial) {
    EvseClient::setSettings(host, (uint32_t)serial);
    NetworkManager::publishEvseDiscovery();
  }
  HttpServer.sendHeader("Location", "/evse?saved=1");
  HttpServer.send(303);
}

// Changes of the charger's registers. The board has no clock, so it sends ages
// and the browser turns them into times.
static void handleEvseLog() {
  static EvseLog log; // too large for the stack
  EvseClient::copyLog(log);
  const uint32_t now = millis();
  char line[176];
  String html;
  html.reserve(4000 + log.count() * 120);
  html += FPSTR(FORM_PAGE_HEAD);
  html += "<h1>Charger register changes</h1><p class=\"state\">Newest first, the "
          "last " + String(EVSE_LOG_SIZE) +
          " since the board started. Each line ends with the "
          "charging power before and at the change. Power jumps over 1 kW have "
          "lines of their own, with the current and voltage per phase.</p><pre>";
  for (uint16_t i = 0; i < log.count(); i++) {
    const EvseLog::Entry &e = log.entry(i);
    const unsigned long age = (now - e.ms) / 1000;
    int n = snprintf(line, sizeof(line),
                     "<span data-s=\"%lu\">%lu s ago</span>  ", age, age);
    if (e.reg == EvseLog::POWER)
      snprintf(line + n, sizeof(line) - n,
               "power %u -> %u W  %.1f/%.1f/%.1f A  %.1f/%.1f/%.1f V\n",
               e.powerBefore * 10, e.power * 10, e.current[0] / 10.0,
               e.current[1] / 10.0, e.current[2] / 10.0, e.volt[0] / 10.0,
               e.volt[1] / 10.0, e.volt[2] / 10.0);
    else
      snprintf(line + n, sizeof(line) - n,
               "0x%02X  %u -> %u  (0x%04X -> 0x%04X)  %u -> %u W\n", e.reg,
               e.before, e.after, e.before, e.after, e.powerBefore * 10,
               e.power * 10);
    html += line;
  }
  html += log.count() ? "</pre>" : "No changes yet.</pre>";
  html += "<p class=\"state\">Values now</p><pre>";
  for (uint8_t r = 0; log.hasValues() && r < EVSE_REG_COUNT; r++) {
    if (EvseLog::skipped(r))
      continue;
    snprintf(line, sizeof(line), "0x%02X  %u (0x%04X)\n", r, log.value(r),
             log.value(r));
    html += line;
  }
  html += "</pre><script>for(const e of document.querySelectorAll('[data-s]'))"
          "e.textContent=new Date(Date.now()-e.dataset.s*1000)"
          ".toLocaleString()</script></main></body></html>";
  HttpServer.sendHeader("Cache-Control", "no-store");
  HttpServer.send(200, "text/html; charset=utf-8", html);
}

static void handleEvseProfile() {
  if (!EvseClient::enabled() ||
      !EvseManager::setProfile(HttpServer.arg("profile")))
    return HttpServer.send(400, "text/plain", "Unknown profile or no charger.");
  HttpServer.send(204);
}

static void handleUpdatePage() {
  String html;
  html.reserve(5000);
  html += FPSTR(FORM_PAGE_HEAD);
  html += "<h1>Firmware update</h1>"
          "<p class=\"state\">Installed version: <b>" FW_VERSION "</b></p>";
  html += FPSTR(UPDATE_PAGE_TAIL);
  HttpServer.sendHeader("Cache-Control", "no-store");
  HttpServer.send(200, "text/html; charset=utf-8", html);
}

static bool updateOk = false;
static String updateError;

// An ESP32-C3 application image, not a bootloader, another chip's firmware or
// some other file: image magic, chip ID, then the app descriptor magic.
static bool isAppImage(const uint8_t *d, size_t len) {
  static const uint8_t APP_DESC_MAGIC[] = {0x32, 0x54, 0xCD, 0xAB};
  constexpr uint8_t CHIP_ID_ESP32C3 = 5;
  return len >= 36 && d[0] == 0xE9 && d[12] == CHIP_ID_ESP32C3 && d[13] == 0 &&
         memcmp(d + 32, APP_DESC_MAGIC, sizeof(APP_DESC_MAGIC)) == 0;
}

// Called for every chunk of the uploaded file. It is written to the spare app
// partition; the running firmware stays active unless Update.end() succeeds.
static void handleUpdateUpload() {
  HTTPUpload &up = HttpServer.upload();
  switch (up.status) {
  case UPLOAD_FILE_START:
    updateOk = false;
    updateError = "";
    Logger::logPrintln("[UPDATE] Receiving " + up.filename);
    break;
  case UPLOAD_FILE_WRITE:
    if (updateError.length())
      break;
    if (up.totalSize == 0) { // first chunk
      if (!isAppImage(up.buf, up.currentSize)) {
        updateError = "This is not a firmware file for this board.";
        break;
      }
      if (!Update.begin(UPDATE_SIZE_UNKNOWN)) {
        updateError = String("Cannot start: ") + Update.errorString();
        break;
      }
    }
    if (Update.write(up.buf, up.currentSize) != up.currentSize) {
      updateError = String("Write failed: ") + Update.errorString();
      Update.abort();
    }
    break;
  case UPLOAD_FILE_END:
    if (updateError.length())
      break;
    if (!Update.isRunning())
      updateError = "The file is empty.";
    else if (Update.end(true)) // also verifies the image checksum
      updateOk = true;
    else
      updateError = "The file is damaged or incomplete.";
    break;
  case UPLOAD_FILE_ABORTED:
    if (Update.isRunning())
      Update.abort();
    updateError = "Upload interrupted.";
    Logger::logPrintln("[UPDATE] " + updateError);
    break;
  }
}

static void handleUpdateDone() {
  if (!updateOk) {
    if (updateError.isEmpty())
      updateError = "No file received.";
    Logger::logPrintln("[UPDATE] " + updateError);
    HttpServer.send(400, "text/plain; charset=utf-8",
                    updateError + " The installed firmware was not changed.");
    updateError = "";
    return;
  }
  Logger::logPrintln("[UPDATE] Installed, restarting.");
  HttpServer.sendHeader("Connection", "close");
  HttpServer.send(200, "text/plain; charset=utf-8", "Installed, restarting.");
  delay(1000); // let the response go out
  ESP.restart();
}

void WebUi::begin() {
  HttpServer.on("/", HTTP_GET, handleRoot);
  HttpServer.on("/api/state", HTTP_GET, handleState);
  HttpServer.on("/mqtt", HTTP_GET, handleMqttPage);
  HttpServer.on("/mqtt", HTTP_POST, handleMqttSave);
  HttpServer.on("/mqtt/reset", HTTP_POST, handleMqttReset);
  HttpServer.on("/evse", HTTP_GET, handleEvsePage);
  HttpServer.on("/evse", HTTP_POST, handleEvseSave);
  HttpServer.on("/evse/log", HTTP_GET, handleEvseLog);
  HttpServer.on("/evse/profile", HTTP_POST, handleEvseProfile);
  HttpServer.on("/update", HTTP_GET, handleUpdatePage);
  HttpServer.on("/update", HTTP_POST, handleUpdateDone, handleUpdateUpload);
}
