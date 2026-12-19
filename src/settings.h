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
  bool idleDim;            // dim the clock and idle images
  uint8_t idleBrightness;
  uint8_t expireMinutes;   // images without duration; 0 keeps them
  bool cloud;              // ask a TuneTrail server what is playing
  String server, profile, token;
  uint8_t transport, interval;
  String adminPassword;    // settings page; empty until chosen
};

Settings &settings();
void settingsLoad();
void settingsSave();

// One-shot request to start in Wi-Fi setup mode on the next boot.
void settingsRequestSetup();
bool settingsTakeSetupRequest();

// Keeps only what is valid in a host name; falls back to the default.
String cleanHostName(const String &raw);
