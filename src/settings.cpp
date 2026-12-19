#include "settings.h"

#include <Preferences.h>

#include "config.h"

// Optional: credentials compiled in are used until a network is saved.
#if __has_include("secrets.h")
#include "secrets.h"
#else
#define WIFI_SSID ""
#define WIFI_PASSWORD ""
#endif

static const char *kNamespace = "tunedisplay";
static Settings current;

Settings &settings() { return current; }

String cleanHostName(const String &raw) {
  String name;
  for (size_t i = 0; i < raw.length() && name.length() < 30; i++) {
    const char c = tolower(raw[i]);
    if (isalnum(c) || (c == '-' && name.length())) name += c;
  }
  return name.length() ? name : String(DEVICE_NAME);
}

void settingsLoad() {
  Preferences store;
  store.begin(kNamespace, false);
  const bool saved = store.isKey("ssid");
  current.ssid = saved ? store.getString("ssid") : String(WIFI_SSID);
  current.password = saved ? store.getString("password") : String(WIFI_PASSWORD);
  if (current.ssid == "your-network") current.ssid = "";  // untouched example
  current.name = cleanHostName(store.getString("name", DEVICE_NAME));
  current.ip = store.getString("ip", "");
  current.gateway = store.getString("gateway", "");
  current.subnet = store.getString("subnet", "");
  current.dns = store.getString("dns", "");
  current.timezone = store.getString("timezone", CLOCK_TIMEZONE);
  current.brightness = store.getUChar("brightness", DEFAULT_ACTIVE_BRIGHTNESS);
  current.rotation = store.getUChar("rotation", PANEL_ROTATION);
  current.red = store.getUChar("red", CLOCK_RED);
  current.green = store.getUChar("green", CLOCK_GREEN);
  current.blue = store.getUChar("blue", CLOCK_BLUE);
  current.splashSeconds = store.getUChar("splash", SPLASH_SECONDS);
  current.idleDim = store.getBool("idledim", false);
  current.idleBrightness = store.getUChar("idlelevel", DEFAULT_IDLE_BRIGHTNESS);
  current.expireMinutes = store.getUChar("expire", DEFAULT_EXPIRE_MINUTES);
  current.cloud = store.getBool("cloudon", false);
  current.server = store.getString("cloudsrv", "");
  current.profile = store.getString("cloudusr", "");
  current.token = store.getString("cloudkey", "");
  current.transport = store.getUChar("cloudmode", CLOUD_AUTO);
  current.interval = store.getUChar("cloudsec", DEFAULT_CLOUD_INTERVAL);
  current.adminPassword = store.getString("adminpw", "");
  store.end();
}

void settingsSave() {
  Preferences store;
  store.begin(kNamespace, false);
  store.putString("ssid", current.ssid);
  store.putString("password", current.password);
  store.putString("name", current.name);
  store.putString("ip", current.ip);
  store.putString("gateway", current.gateway);
  store.putString("subnet", current.subnet);
  store.putString("dns", current.dns);
  store.putString("timezone", current.timezone);
  store.putUChar("brightness", current.brightness);
  store.putUChar("rotation", current.rotation);
  store.putUChar("red", current.red);
  store.putUChar("green", current.green);
  store.putUChar("blue", current.blue);
  store.putUChar("splash", current.splashSeconds);
  store.putBool("idledim", current.idleDim);
  store.putUChar("idlelevel", current.idleBrightness);
  store.putUChar("expire", current.expireMinutes);
  store.putBool("cloudon", current.cloud);
  store.putString("cloudsrv", current.server);
  store.putString("cloudusr", current.profile);
  store.putString("cloudkey", current.token);
  store.putUChar("cloudmode", current.transport);
  store.putUChar("cloudsec", current.interval);
  store.putString("adminpw", current.adminPassword);
  store.end();
}

void settingsRequestSetup() {
  Preferences store;
  store.begin(kNamespace, false);
  store.putBool("setup", true);
  store.end();
}

bool settingsTakeSetupRequest() {
  Preferences store;
  store.begin(kNamespace, false);
  const bool requested = store.getBool("setup", false);
  if (requested) store.remove("setup");
  store.end();
  return requested;
}
