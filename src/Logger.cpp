#include "Logger.h"
#include "NetworkManager.h"

void Logger::logPrint(const String &text) {
  Serial.print(text);
  NetworkManager::writeTelnet(text);
}

void Logger::logPrintln(const String &text) {
  Serial.println(text);
  NetworkManager::writeTelnet(text + "\n");
}
