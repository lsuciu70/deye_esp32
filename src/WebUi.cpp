#include "WebUi.h"
#include "NetworkManager.h"
#include "web_page.h"
#include <LsuWifi.h>

// Shared with LsuWifi, which owns /wifi and the server itself
#define HttpServer LsuWifi.server()

static void handleRoot() {
  HttpServer.sendHeader("Cache-Control", "no-cache");
  HttpServer.send_P(200, "text/html; charset=utf-8", WEB_PAGE_HTML);
}

static void handleState() {
  const char *state = NetworkManager::lastStateJson();
  String body;
  body.reserve(strlen(state) + 64);
  body += "{\"online\":";
  body += NetworkManager::isInverterOnline() ? "true" : "false";
  body += ",\"mqtt\":\"";
  body += NetworkManager::mqttStatus();
  body += "\",\"age_ms\":";
  // -1 = no complete reading since boot
  body += state[0] ? String(millis() - NetworkManager::lastStateMs()) : "-1";
  body += ",\"state\":";
  body += state[0] ? state : "null";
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
  html += FPSTR(MQTT_PAGE_HEAD);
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

void WebUi::begin() {
  HttpServer.on("/", HTTP_GET, handleRoot);
  HttpServer.on("/api/state", HTTP_GET, handleState);
  HttpServer.on("/mqtt", HTTP_GET, handleMqttPage);
  HttpServer.on("/mqtt", HTTP_POST, handleMqttSave);
  HttpServer.on("/mqtt/reset", HTTP_POST, handleMqttReset);
}
