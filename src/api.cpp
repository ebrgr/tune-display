// Local HTTP API, compatible with the Tuneshine local API used by scrobbling
// clients. It never erases device or Wi-Fi settings over HTTP. Known
// difference: requests sent by a browser from another origin are refused.
#include "api.h"

#include <ArduinoJson.h>
#include <WebServer.h>
#include <WiFi.h>
#include <webp/decode.h>
#include <esp_heap_caps.h>

#include "cloud.h"
#include "config.h"
#include "fetch.h"
#include "media.h"
#include "openapi.h"
#include "panel.h"
#include "settings.h"
#include "web.h"

static WebServer server(80);
static bool inSetupMode = false;

static uint8_t *upload = nullptr;  // incoming file, in PSRAM
static size_t uploadSize = 0;
static bool uploadTooLarge = false;

static uint8_t *shown = nullptr;  // current file, served by /artwork
static size_t shownSize = 0;      // 0 means no image on the panel
static bool shownIdle = false;    // a screensaver image, per metadata "idle"

static String metadata;    // JSON object describing the image, or empty
static String imageError;  // reported as lastImageError

// Download requested by URL, done after the reply has been sent.
static String pendingUrl;
static uint32_t pendingTimeoutMs = 0;

// The cover announced by the TuneTrail server, kept apart from the local image.
static uint8_t *remote = nullptr;
static size_t remoteSize = 0;
static CloudTrack remoteTrack;

enum class Source { kNone, kLocal, kRemote };
static Source presented = Source::kNone;

// Auto clear. With "duration" in the metadata the image goes after the track;
// without it, after the configured time, unless it is an idle image.
static uint32_t clearStartedAt = 0;
static uint32_t clearAfterMs = 0;  // 0 means no timer

static void sendStatus(int code, const char *message) {
  JsonDocument doc;
  if (code == 200) {
    doc["status"] = "ok";
  } else {
    doc["message"] = message;
  }
  String body;
  serializeJson(doc, body);
  server.send(code, "application/json", body);
}

static bool refused() {
  if (sameOrigin(server)) return false;
  sendStatus(403, "Cross-site request refused");
  return true;
}

// Keeps the metadata when it is a JSON object, and arms the auto clear timer.
static void storeMetadata(JsonDocument &doc) {
  metadata = "";
  clearAfterMs = 0;
  shownIdle = false;
  clearStartedAt = millis();
  if (!doc.is<JsonObject>()) {
    clearAfterMs = settings().expireMinutes * 60000UL;
    return;
  }
  // These describe the request, not the image.
  doc.remove("timeoutMs");
  doc.remove("animation");
  doc.remove("lastImageError");
  serializeJson(doc, metadata);
  shownIdle = doc["idle"] | false;
  const double seconds = doc["duration"] | 0.0;
  if (shownIdle) return;
  if (seconds > 0 && seconds <= 24 * 60 * 60) {
    clearAfterMs = (uint32_t)((seconds + CLEAR_GRACE_SECONDS) * 1000);
  } else {
    clearAfterMs = settings().expireMinutes * 60000UL;
  }
}

static void storeMetadata(const String &raw) {
  JsonDocument doc;
  if (deserializeJson(doc, raw)) doc.clear();
  storeMetadata(doc);
}

// A local active image wins, then the cloud cover, then a local idle image.
static Source wanted() {
  if (shownSize && !shownIdle) return Source::kLocal;
  if (remoteSize) return Source::kRemote;
  return shownSize ? Source::kLocal : Source::kNone;
}

// Draws the winning source when it changes, or again when redraw is set.
static void present(bool redraw = false) {
  const Source source = wanted();
  if (source == presented && !redraw) return;
  presented = source;
  if (source == Source::kRemote) {
    mediaShow(remote, remoteSize);
  } else if (source == Source::kLocal) {
    WebPBitstreamFeatures info;
    if (WebPGetFeatures(shown, shownSize, &info) == VP8_STATUS_OK &&
        info.width == kPanelSize && info.height == kPanelSize) {
      mediaShow(shown, shownSize);
    } else {
      mediaShowScaled(shown, shownSize);
    }
  } else {
    mediaStop();
    panelClear();
  }
}

static void dropRemote() {
  remoteSize = 0;
  remoteTrack = CloudTrack();
  present();
}

static void takeCloud() {
  bool changed = false;
  if (cloudTake(remoteTrack, remote, remoteSize, changed)) {
    present(changed && wanted() == Source::kRemote);
  }
  // In case the server stops answering before saying the track ended.
  const time_t now = time(nullptr);
  if (remoteSize && remoteTrack.duration && remoteTrack.startedAt &&
      now > 1700000000 &&
      now > (time_t)(remoteTrack.startedAt + remoteTrack.duration +
                     CLOUD_GRACE_SECONDS)) {
    dropRemote();
  }
}

static void clearImage() {
  shownSize = 0;
  shownIdle = false;
  metadata = "";
  imageError = "";
  clearAfterMs = 0;
  present(true);
}

static void handleUploadChunk() {
  HTTPUpload &part = server.upload();
  if (part.name != "image") return;
  if (part.status == UPLOAD_FILE_START) {
    uploadSize = 0;
    uploadTooLarge = false;
  } else if (part.status == UPLOAD_FILE_WRITE) {
    if (uploadTooLarge || uploadSize + part.currentSize > MAX_IMAGE_BYTES) {
      uploadTooLarge = true;
      return;
    }
    memcpy(upload + uploadSize, part.buf, part.currentSize);
    uploadSize += part.currentSize;
  }
}

static void handleImageUpload() {
  const size_t size = uploadSize;
  uploadSize = 0;  // never reuse a previous request's file
  if (uploadTooLarge) {
    uploadTooLarge = false;
    sendStatus(413, "Image too large");
    return;
  }
  if (size == 0) {
    sendStatus(400, "Send a multipart 'image' field with a 64x64 WebP");
    return;
  }
  const char *error = mediaProbeUpload(upload, size);
  if (error) {
    sendStatus(400, error);
    return;
  }
  // The current animation reads from "shown": stop it before overwriting.
  mediaStop();
  memcpy(shown, upload, size);
  error = mediaShow(shown, size);
  if (error) {
    clearImage();
    sendStatus(400, error);
    return;
  }
  shownSize = size;
  pendingUrl = "";
  imageError = "";
  storeMetadata(server.arg("metadata"));
  presented = Source::kLocal;  // already on screen
  present();
  sendStatus(200, "");
}

// JSON body: an imageUrl to fetch, or new metadata for the current image.
static void handleImageJson() {
  JsonDocument doc;
  if (deserializeJson(doc, server.arg("plain")) || !doc.is<JsonObject>()) {
    sendStatus(400, "Send JSON or multipart/form-data");
    return;
  }
  const String url = doc["imageUrl"] | "";
  JsonDocument current;
  deserializeJson(current, metadata);
  const String currentUrl = current["imageUrl"] | "";

  if (!url.length()) {
    if (!shownSize) {
      sendStatus(409, "No local image to update");
      return;
    }
    if (currentUrl.length()) doc["imageUrl"] = currentUrl;
  } else if (!url.startsWith("http://")) {
    sendStatus(400, "imageUrl must be http://");
    return;
  } else if (url != currentUrl || !shownSize) {
    pendingUrl = url;
    pendingTimeoutMs = constrain(doc["timeoutMs"] | 10000, 1, 60000);
    imageError = "";
  }
  storeMetadata(doc);
  sendStatus(200, "");
}

static void handlePostImage() {
  if (refused()) {
    uploadSize = 0;
    return;
  }
  if (server.header("Content-Type").startsWith("multipart/")) {
    handleImageUpload();
  } else {
    handleImageJson();
  }
}

static void fetchPending() {
  const String url = pendingUrl;
  pendingUrl = "";
  size_t size = 0;
  const char *error =
      fetchImage(url, upload, MAX_IMAGE_BYTES, size, pendingTimeoutMs);
  if (!error) {
    WebPBitstreamFeatures info;
    const bool panelSized =
        WebPGetFeatures(upload, size, &info) == VP8_STATUS_OK &&
        info.width == kPanelSize && info.height == kPanelSize;
    if (panelSized) {
      error = mediaProbeUpload(upload, size);
      if (!error) {
        mediaStop();
        memcpy(shown, upload, size);
        error = mediaShow(shown, size);
        if (error) clearImage();
      }
    } else {
      error = mediaShowScaled(upload, size);
      if (!error) memcpy(shown, upload, size);
    }
  }
  if (error) {
    imageError = error;
    return;
  }
  shownSize = size;
  presented = Source::kLocal;  // already on screen
  present();
}

// A body, if any, becomes the metadata of "no image".
static void handleDeleteImage() {
  if (refused()) return;
  clearImage();
  pendingUrl = "";
  JsonDocument doc;
  if (!deserializeJson(doc, server.arg("plain")) && doc.is<JsonObject>()) {
    serializeJson(doc, metadata);
  }
  sendStatus(200, "");
}

static int idleLevel() {
  return settings().idleDim ? settings().idleBrightness : settings().brightness;
}

static void handleState() {
  JsonDocument doc;
  doc["name"] = settings().name;
  doc["firmwareVersion"] = FIRMWARE_VERSION;
  doc["hardwareId"] = WiFi.macAddress();
  doc["mode"] = cloudEnabled() ? "cloud" : "api";
  doc["createdAt"] = "";
  doc["wifi"]["status"] = "connected";
  doc["wifi"]["rssi"] = WiFi.RSSI();
  // Diagnostic extension: TLS needs internal RAM.
  doc["memory"]["freeInternal"] = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
  doc["memory"]["largestInternalBlock"] =
      heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL);
  doc["config"]["brightness"]["base"] = idleLevel();
  doc["config"]["brightness"]["active"] = settings().brightness;
  doc["config"]["brightness"]["idle"] = idleLevel();
  doc["config"]["animation"] = "none";
  doc["imageSource"] = presented == Source::kLocal    ? "local"
                       : presented == Source::kRemote ? "remote"
                                                      : "system";
  if (metadata.length() || imageError.length()) {
    JsonDocument local;
    if (deserializeJson(local, metadata)) local.to<JsonObject>();
    if (imageError.length()) {
      local["lastImageError"] = imageError;
    } else {
      local["lastImageError"] = nullptr;
    }
    doc["localMetadata"] = local;
  } else {
    doc["localMetadata"] = nullptr;
  }
  JsonDocument cloudMetadata;
  if (remoteTrack.playing && !deserializeJson(cloudMetadata, remoteTrack.metadata)) {
    cloudMetadata["lastImageError"] = nullptr;
    doc["remoteMetadata"] = cloudMetadata;
  } else {
    doc["remoteMetadata"] = nullptr;
  }
  String body;
  serializeJson(doc, body);
  server.send(200, "application/json", body);
}

// "active", "idle" or both; saved only when something changes.
static void handleBrightness() {
  if (refused()) return;
  JsonDocument doc;
  const bool parsed = !deserializeJson(doc, server.arg("plain"));
  const bool hasActive = parsed && doc["active"].is<int>();
  const bool hasIdle = parsed && doc["idle"].is<int>();
  if (!hasActive && !hasIdle) {
    sendStatus(400, "Send JSON with 'active' and/or 'idle' from 1 to 100");
    return;
  }
  Settings &s = settings();
  const uint8_t active =
      hasActive ? constrain(doc["active"].as<int>(), 1, MAX_BRIGHTNESS)
                : s.brightness;
  const uint8_t idle =
      hasIdle ? constrain(doc["idle"].as<int>(), 1, MAX_BRIGHTNESS)
              : s.idleBrightness;
  const bool dim = hasIdle || s.idleDim;
  if (active != s.brightness || idle != s.idleBrightness || dim != s.idleDim) {
    s.brightness = active;
    s.idleBrightness = idle;
    s.idleDim = dim;
    settingsSave();
  }
  sendStatus(200, "");
}

// The artwork on screen, or the stored local file when nothing is shown.
static void handleArtwork() {
  const bool cloud = presented == Source::kRemote;
  const uint8_t *data = cloud ? remote : shown;
  const size_t size = cloud ? remoteSize : shownSize;
  if (!size) {
    sendStatus(404, "No artwork");
    return;
  }
  const char *type = mediaType(data, size);
  if (server.method() == HTTP_HEAD) {
    server.setContentLength(size);
    server.send(200, type, "");
    return;
  }
  server.send_P(200, type, reinterpret_cast<const char *>(data), size);
}

// POST /image takes both multipart files and JSON. A handler registered with
// server.on() and an upload callback receives other bodies as "raw" data, after
// a multi-second read, and leaves arg("plain") empty. This one declines raw, so
// JSON arrives as usual.
class ImagePostHandler : public RequestHandler {
 public:
  bool canHandle(HTTPMethod method, String uri) override {
    return method == HTTP_POST && uri == "/image";
  }
  bool canUpload(String uri) override { return uri == "/image"; }
  void upload(WebServer &, String, HTTPUpload &) override {
    handleUploadChunk();
  }
  bool handle(WebServer &, HTTPMethod method, String uri) override {
    if (!canHandle(method, uri)) return false;
    handlePostImage();
    return true;
  }
};

bool apiBegin(bool setupMode, const String &networks, bool openAccess) {
  inSetupMode = setupMode;
  upload = static_cast<uint8_t *>(ps_malloc(MAX_IMAGE_BYTES));
  shown = static_cast<uint8_t *>(ps_malloc(MAX_IMAGE_BYTES));
  remote = static_cast<uint8_t *>(ps_malloc(MAX_CLOUD_IMAGE_BYTES));
  if (!upload || !shown || !remote) return false;

  static const char *kHeaders[] = {"Content-Type", "Origin"};
  server.collectHeaders(kHeaders, 2);

  server.on("/health", HTTP_GET, [] {
    server.send(200, "application/json", "{\"status\":\"alive\"}");
  });
  server.on("/openapi.json", HTTP_GET, [] {
    server.send_P(200, "application/json", kOpenApi);
  });
  server.on("/state", HTTP_GET, handleState);
  server.addHandler(new ImagePostHandler());  // owned by the server
  server.on("/image", HTTP_DELETE, handleDeleteImage);
  server.on("/brightness", HTTP_POST, handleBrightness);
  server.on("/artwork", HTTP_GET, handleArtwork);
  server.on("/artwork", HTTP_HEAD, handleArtwork);
  server.onNotFound([] { sendStatus(404, "Not found"); });
  webRegister(server, setupMode, networks, openAccess);
  server.begin();
  return true;
}

bool apiHasImage() { return presented != Source::kNone; }

void apiLoop() {
  server.handleClient();
  if (pendingUrl.length()) fetchPending();
  // Unsigned subtraction stays correct when millis() wraps around.
  if (clearAfterMs && millis() - clearStartedAt >= clearAfterMs) clearImage();
  takeCloud();
  mediaLoop();

  // The clock and idle images use the idle level; the setup screen does not.
  const bool active = presented == Source::kRemote ||
                      (presented == Source::kLocal && !shownIdle);
  const int target =
      inSetupMode || active ? settings().brightness : idleLevel();
  if (target != panelBrightness()) panelSetBrightness(target);
}
