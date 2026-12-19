#include "WebUi.h"
#include "NetworkManager.h"
#include "web_page.h"
#include <WebServer.h>

WebServer HttpServer(80);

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
  body += ",\"age_ms\":";
  // -1 = no complete reading since boot
  body += state[0] ? String(millis() - NetworkManager::lastStateMs()) : "-1";
  body += ",\"state\":";
  body += state[0] ? state : "null";
  body += "}";
  HttpServer.sendHeader("Cache-Control", "no-store");
  HttpServer.send(200, "application/json", body);
}

void WebUi::begin() {
  HttpServer.on("/", HTTP_GET, handleRoot);
  HttpServer.on("/api/state", HTTP_GET, handleState);
  HttpServer.onNotFound([]() { HttpServer.send(404, "text/plain", "Not found"); });
  HttpServer.begin();
}

void WebUi::handle() { HttpServer.handleClient(); }
