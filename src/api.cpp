// Local HTTP API, compatible with the subset of the Tuneshine local API used by
// scrobbling clients. It never erases device or Wi-Fi settings over HTTP.
#include "api.h"

#include <ArduinoJson.h>
#include <WebServer.h>
#include <WiFi.h>
#include <webp/decode.h>

#include "config.h"
#include "panel.h"
#include "settings.h"
#include "web.h"

static WebServer server(80);

static uint8_t *upload = nullptr;  // incoming file, in PSRAM
static size_t uploadSize = 0;
static bool uploadTooLarge = false;

static uint8_t *shown = nullptr;  // last accepted file, served by /artwork
static size_t shownSize = 0;

static String metadata;  // JSON object of the current image, or empty

// Auto clear: armed only when the metadata carries a usable "duration".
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

// Keeps the metadata only when it parses as a JSON object. trackName,
// artistName and albumName are stored for /state. "duration" (track length in
// seconds) is our addition and arms the auto clear timer; other clients do not
// send it, and then the image stays until DELETE /image.
static void storeMetadata(const String &raw) {
  JsonDocument doc;
  metadata = "";
  clearAfterMs = 0;
  if (deserializeJson(doc, raw) || !doc.is<JsonObject>()) return;
  serializeJson(doc, metadata);
  const double seconds = doc["duration"] | 0.0;
  if (seconds > 0 && seconds <= 24 * 60 * 60) {
    clearStartedAt = millis();
    clearAfterMs = (uint32_t)((seconds + CLEAR_GRACE_SECONDS) * 1000);
  }
}

static void clearImage() {
  panelClear();
  shownSize = 0;
  metadata = "";
  clearAfterMs = 0;
}

static void handleUploadChunk() {
  // The server may call this for non-multipart bodies too (e.g. a JSON POST),
  // where there is no upload object to read.
  if (!server.header("Content-Type").startsWith("multipart/")) return;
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

static void handlePostImage() {
  if (!sameOrigin(server)) {
    uploadSize = 0;
    sendStatus(403, "Cross-site request refused");
    return;
  }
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

  WebPBitstreamFeatures info;
  if (WebPGetFeatures(upload, size, &info) != VP8_STATUS_OK) {
    sendStatus(400, "Invalid image format. Must be WebP.");
    return;
  }
  if (info.width != kPanelSize || info.height != kPanelSize) {
    sendStatus(400, "Image must be 64x64");
    return;
  }
  if (info.has_animation) {
    sendStatus(400, "Animated WebP is not supported yet");
    return;
  }

  static uint8_t rgba[kPanelSize * kPanelSize * 4];
  if (!WebPDecodeRGBAInto(upload, size, rgba, sizeof(rgba), kPanelSize * 4)) {
    sendStatus(400, "Could not decode the image");
    return;
  }

  panelShow(rgba);
  memcpy(shown, upload, size);
  shownSize = size;
  storeMetadata(server.arg("metadata"));
  sendStatus(200, "");
}

static void handleDeleteImage() {
  if (!sameOrigin(server)) {
    sendStatus(403, "Cross-site request refused");
    return;
  }
  clearImage();
  sendStatus(200, "");
}

static void handleState() {
  JsonDocument doc;
  doc["name"] = settings().name;
  doc["firmwareVersion"] = FIRMWARE_VERSION;
  doc["hardwareId"] = WiFi.macAddress();
  doc["mode"] = "api";
  doc["createdAt"] = "";
  doc["wifi"]["status"] = "connected";
  doc["config"]["brightness"]["base"] = settings().brightness;
  doc["config"]["brightness"]["active"] = panelBrightness();
  doc["config"]["brightness"]["idle"] = panelBrightness();
  doc["config"]["animation"] = "none";
  doc["imageSource"] = shownSize ? "local" : "system";
  if (metadata.length()) {
    doc["localMetadata"] = serialized(metadata);
  } else {
    doc["localMetadata"] = nullptr;
  }
  doc["remoteMetadata"] = nullptr;
  String body;
  serializeJson(doc, body);
  server.send(200, "application/json", body);
}

// Only "active" matters here: there is no idle image yet.
static void handleBrightness() {
  if (!sameOrigin(server)) {
    sendStatus(403, "Cross-site request refused");
    return;
  }
  JsonDocument doc;
  if (deserializeJson(doc, server.arg("plain")) || !doc["active"].is<int>()) {
    sendStatus(400, "Send JSON with 'active' from 1 to 100");
    return;
  }
  panelSetBrightness(doc["active"].as<int>());
  sendStatus(200, "");
}

static void handleArtwork() {
  if (!shownSize) {
    sendStatus(404, "No artwork");
    return;
  }
  server.send_P(200, "image/webp", reinterpret_cast<const char *>(shown),
                shownSize);
}

bool apiBegin(bool setupMode, const String &networks) {
  upload = static_cast<uint8_t *>(ps_malloc(MAX_IMAGE_BYTES));
  shown = static_cast<uint8_t *>(ps_malloc(MAX_IMAGE_BYTES));
  if (!upload || !shown) return false;

  static const char *kHeaders[] = {"Content-Type", "Origin"};
  server.collectHeaders(kHeaders, 2);

  server.on("/health", HTTP_GET, [] {
    server.send(200, "application/json", "{\"status\":\"alive\"}");
  });
  server.on("/state", HTTP_GET, handleState);
  server.on("/image", HTTP_POST, handlePostImage, handleUploadChunk);
  server.on("/image", HTTP_DELETE, handleDeleteImage);
  server.on("/brightness", HTTP_POST, handleBrightness);
  server.on("/artwork", HTTP_GET, handleArtwork);
  server.onNotFound([] { sendStatus(404, "Not found"); });
  webRegister(server, setupMode, networks);
  server.begin();
  return true;
}

bool apiHasImage() { return shownSize > 0; }

void apiLoop() {
  server.handleClient();
  // Unsigned subtraction stays correct when millis() wraps around.
  if (clearAfterMs && millis() - clearStartedAt >= clearAfterMs) clearImage();
}
