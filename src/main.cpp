// 64x64 album cover display for the Adafruit Matrix Portal S3.
#include <Arduino.h>
#include <ESPmDNS.h>
#include <WiFi.h>

#include "api.h"
#include "config.h"
#include "panel.h"
#include "screen.h"

#if __has_include("secrets.h")
#include "secrets.h"
#else
#error "Copy include/secrets.example.h to include/secrets.h and fill it in."
#endif

// Stops with a message on the serial console; the board stays reachable by USB.
static void halt(const char *reason) {
  while (true) {
    Serial.println(reason);
    delay(5000);
  }
}

// Unique per board, e.g. tune-display-1a2b.local
static String hostName() {
  String mac = WiFi.macAddress();
  mac.replace(":", "");
  String suffix = mac.substring(mac.length() - 4);
  suffix.toLowerCase();
  return String(DEVICE_NAME) + "-" + suffix;
}

void setup() {
  Serial.begin(115200);
  delay(1500);  // give the USB console time to attach

  if (!panelBegin()) halt("Matrix driver failed to start");
  screenSplash();

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  // Modem sleep adds latency and drops replies; the board is mains powered.
  WiFi.setSleep(false);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  while (WiFi.status() != WL_CONNECTED) {
    Serial.println("Connecting to Wi-Fi...");
    delay(1000);
  }

  screenStartClock();

  if (!apiBegin()) halt("Not enough PSRAM for the image buffers");

  String name = hostName();
  if (MDNS.begin(name.c_str())) MDNS.addService("http", "tcp", 80);
}

// Repeated so that a serial monitor opened after boot still shows the address.
static void printAddress() {
  static uint32_t last = 0;
  if (last && millis() - last < 10000) return;
  last = millis();
  Serial.printf("Ready: http://%s.local  (http://%s)\n", hostName().c_str(),
                WiFi.localIP().toString().c_str());
}

void loop() {
  apiLoop();
  screenLoop(apiHasImage());
  printAddress();
  delay(2);
}
