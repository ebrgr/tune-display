#pragma once
#include <Arduino.h>

// Options changed from the web page and kept in flash (NVS), so they survive
// firmware updates.
struct Settings {
  String ssid, password;
  String name;                       // host name: <name>.local
  String ip, gateway, subnet, dns;   // empty ip means DHCP
  String timezone;                   // POSIX TZ string
  uint8_t brightness, rotation;
  uint8_t red, green, blue;          // clock digits
  uint8_t splashSeconds;
};

Settings &settings();
void settingsLoad();
void settingsSave();

// One-shot request to start in Wi-Fi setup mode on the next boot.
void settingsRequestSetup();
bool settingsTakeSetupRequest();

// Keeps only what is valid in a host name; falls back to the default.
String cleanHostName(const String &raw);
