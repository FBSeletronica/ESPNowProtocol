#pragma once

#include <cstdint>
#include <cstring>

#define WIFI_STA 1

struct MockWiFi {
  void mode(int) {}
  void macAddress(uint8_t *mac) { memset(mac, 0xA0, 6); }
};

extern MockWiFi WiFi;
