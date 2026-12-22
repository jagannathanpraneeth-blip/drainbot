#pragma once
#include "Arduino.h"
enum wifi_mode_t { WIFI_AP = 2 };
struct IPAddress { String toString() const; };
struct WiFiClass {
  bool mode(wifi_mode_t);
  bool softAP(const char*, const char* = nullptr, int = 1, int = 0, int = 4, bool = false);
  IPAddress softAPIP();
};
extern WiFiClass WiFi;
