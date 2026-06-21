#pragma once
#include <Arduino.h>

class Logger {
public:
  static void logPrint(const String &text);
  static void logPrintln(const String &text);
};
