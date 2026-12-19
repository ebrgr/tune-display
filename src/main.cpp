// 64x64 album cover display for the Adafruit Matrix Portal S3.
#include <Arduino.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <WiFi.h>

#include "api.h"
#include "cloud.h"
#include "panel.h"
#include "screen.h"
#include "settings.h"
#include "web.h"

static constexpr int kBootButton = 0;
static constexpr uint32_t kConnectTimeoutMs = 30000;
static constexpr uint32_t kSetupRetryMs = 5 * 60 * 1000;
static const char *kSetupNetwork = "tunedisplay-setup";

static bool setupMode = false;
static DNSServer dns;

// Stops with a message on the serial console; the board stays reachable by USB.
static void halt(const char *reason) {
  while (true) {
    Serial.println(reason);
    delay(5000);
  }
}

// A static address is applied only when every part is valid.
static void applyStaticAddress() {
  const Settings &s = settings();
  IPAddress ip, gateway, subnet, resolver;
  if (!ip.fromString(s.ip) || !gateway.fromString(s.gateway)) return;
  if (!subnet.fromString(s.subnet)) subnet = IPAddress(255, 255, 255, 0);
  if (!resolver.fromString(s.dns)) resolver = gateway;
  WiFi.config(ip, gateway, subnet, resolver);
}

static bool connectWifi() {
  WiFi.mode(WIFI_STA);
  WiFi.setHostname(settings().name.c_str());
  applyStaticAddress();
  WiFi.setAutoReconnect(true);
  // Modem sleep adds latency and drops replies; the board is mains powered.
  WiFi.setSleep(false);
  WiFi.begin(settings().ssid.c_str(), settings().password.c_str());
  const uint32_t start = millis();
  while (WiFi.status() != WL_CONNECTED) {
    if (millis() - start > kConnectTimeoutMs) return false;
    Serial.println("Connecting to Wi-Fi...");
    delay(1000);
  }
  return true;
}

// Options for the network field, scanned before the access point starts.
static String scanNetworks() {
  String options;
  const int found = WiFi.scanNetworks();
  for (int i = 0; i < found && i < 20; i++) {
    String ssid = WiFi.SSID(i);
    ssid.replace("&", "&amp;");
    ssid.replace("\"", "&quot;");
    ssid.replace("<", "&lt;");
    options += "<option value=\"" + ssid + "\">";
  }
  WiFi.scanDelete();
  return options;
}

static void startSetupMode(bool openAccess) {
  setupMode = true;
  WiFi.disconnect(true);
  WiFi.mode(WIFI_STA);
  const String networks = scanNetworks();
  WiFi.mode(WIFI_AP);
  WiFi.softAP(kSetupNetwork);
  dns.start(53, "*", WiFi.softAPIP());
  if (!apiBegin(true, networks, openAccess)) halt("Not enough PSRAM for the image buffers");
  screenSetup();
}

void setup() {
  Serial.begin(115200);
  delay(1500);  // give the USB console time to attach
  pinMode(kBootButton, INPUT_PULLUP);

  settingsLoad();
  if (!panelBegin()) halt("Matrix driver failed to start");
  panelSetRotation(settings().rotation);
  panelSetBrightness(settings().brightness);
  screenSplash();

  const bool requested = settingsTakeSetupRequest();
  if (requested || !settings().ssid.length() || !connectWifi()) {
    // Only the button proves presence: an outage must not open the page.
    startSetupMode(requested);
    return;
  }

  screenStartClock();
  if (!apiBegin(false, "", false)) halt("Not enough PSRAM for the image buffers");
  cloudBegin();
  if (MDNS.begin(settings().name.c_str())) {
    MDNS.addService("http", "tcp", 80);
    MDNS.addService("tuneshine", "tcp", 80);  // found by Tuneshine clients
  }
}

// Holding BOOT for three seconds while running restarts into setup mode, e.g.
// to undo a wrong static address.
static void checkBootButton() {
  static uint32_t pressedAt = 0;
  if (digitalRead(kBootButton) == HIGH) {
    pressedAt = 0;
  } else if (!pressedAt) {
    pressedAt = millis();
  } else if (millis() - pressedAt > 3000) {
    settingsRequestSetup();
    ESP.restart();
  }
}

// Repeated so that a serial monitor opened after boot still shows the address.
static void printAddress() {
  static uint32_t last = 0;
  if (last && millis() - last < 10000) return;
  last = millis();
  Serial.printf("Ready: http://%s.local  (http://%s)\n",
                settings().name.c_str(), WiFi.localIP().toString().c_str());
}

void loop() {
  apiLoop();
  checkBootButton();
  if (webRestartPending()) {
    delay(1000);  // let the reply reach the browser
    ESP.restart();
  }
  if (setupMode) {
    dns.processNextRequest();
    // A saved network may only be down for a while: try it again.
    if (settings().ssid.length() && !WiFi.softAPgetStationNum() &&
        millis() > kSetupRetryMs) {
      ESP.restart();
    }
  } else {
    screenLoop(apiHasImage());
    printAddress();
  }
  delay(2);
}
