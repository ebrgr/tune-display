// Contract (TuneTrail 0.0.233, events from ISSUE-392): GET
// /apis/tunetrail/v1/display?user=&since= answers 204 or JSON; /display/events
// sends "track" events with the same JSON, a ": ping" every 25 s and closes the
// stream every 5 minutes. A private profile needs one of its API keys.
#include "cloud.h"

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>

#include "config.h"
#include "fetch.h"
#include "settings.h"

extern const uint8_t kRootBundle[] asm(
    "_binary_data_cert_x509_crt_bundle_bin_start");

static constexpr uint32_t kTimeoutMs = 10000;
static constexpr uint32_t kSilenceMs = 60000;    // two missed pings
static constexpr uint32_t kOutageMs = 600000;    // then forget the cover
static constexpr size_t kMaxJson = 4096;

// Copied at start: changing the settings restarts the board.
static struct {
  String server, profile, token;
  uint8_t transport, interval;
  bool https;
} config;

static SemaphoreHandle_t lock = nullptr;
static volatile bool retryRequested = false;

// Shared with the main loop, under lock.
static CloudTrack pending;
static bool dirty = false;
static uint8_t *latest = nullptr;
static size_t latestSize = 0;
static String status = "desativado";
static uint32_t lastTrackAt = 0;

// Task only.
static uint8_t *incoming = nullptr;
static String lastToken, lastImage;
static uint32_t lastContactAt = 0;
static WiFiClient streamPlain, fetchPlain;
static WiFiClientSecure secure;  // TLS: one session at a time, to save RAM

static void setStatus(const String &text) {
  xSemaphoreTake(lock, portMAX_DELAY);
  status = text;
  xSemaphoreGive(lock);
}

static void publish(const CloudTrack &track, size_t size) {
  xSemaphoreTake(lock, portMAX_DELAY);
  pending = track;
  if (size) memcpy(latest, incoming, size);
  latestSize = size;
  dirty = true;
  if (track.playing) lastTrackAt = millis();
  xSemaphoreGive(lock);
}

static String encode(const String &raw) {
  String out;
  for (size_t i = 0; i < raw.length(); i++) {
    const uint8_t c = raw[i];
    if (isalnum(c) || strchr("-._~", c)) {
      out += (char)c;
    } else {
      char hex[4];
      snprintf(hex, sizeof(hex), "%%%02X", c);
      out += hex;
    }
  }
  return out;
}

static String displayUrl(const char *route) {
  return config.server + "/apis/tunetrail/v1/display" + route +
         "?user=" + encode(config.profile);
}

// Redirects stay disabled, so the key never travels to another host.
static bool open(HTTPClient &http, WiFiClient &plain, const String &url) {
  http.setConnectTimeout(kTimeoutMs);
  http.setTimeout(kTimeoutMs);
  http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
  const bool ok = http.begin(config.https ? secure : plain, url);
  if (ok && config.token.length()) {
    http.addHeader("Authorization", "Token " + config.token);
  }
  return ok;
}

static void reportFailure(int code) {
  if (code == 401 || code == 403 || code == 404) {
    setStatus("sem acesso: confira o servidor, o perfil e a chave");
  } else if (code < 0 && config.https) {
    setStatus("falha na conexão segura (certificado, memória ou rede)");
  } else if (code < 0) {
    setStatus("sem conexão com o servidor");
  } else {
    setStatus("o servidor respondeu " + String(code));
  }
}

// imageUrl is relative to the server; anything else is ignored.
static size_t downloadCover(const String &path) {
  if (!path.startsWith("/") || path.startsWith("//")) return 0;
  HTTPClient http;
  if (!open(http, fetchPlain, config.server + path)) return 0;
  size_t size = 0;
  if (http.GET() == HTTP_CODE_OK &&
      http.getSize() <= (int)MAX_CLOUD_IMAGE_BYTES) {
    BufferSink sink(incoming, MAX_CLOUD_IMAGE_BYTES);
    if (http.writeToStream(&sink) > 0 && !sink.full()) size = sink.size();
  }
  http.end();
  return size;
}

static void handle(const JsonDocument &doc) {
  const String token = doc["token"] | "";
  if (token.length() && token == lastToken) return;
  lastToken = token;
  CloudTrack track;
  track.playing = doc["playing"] | false;
  if (!track.playing) {
    lastImage = "";
    publish(track, 0);
    return;
  }
  track.duration = doc["duration"] | 0;
  track.startedAt = doc["startedAt"] | 0;
  JsonDocument metadata;
  for (const char *key : {"trackName", "artistName", "albumName", "duration",
                          "startedAt", "imageUrl"}) {
    if (!doc[key].isNull()) metadata[key] = doc[key];
  }
  serializeJson(metadata, track.metadata);

  const String path = doc["imageUrl"] | "";
  size_t size = 0;
  if (path.length() && path == lastImage) {
    size = latestSize;  // same cover: nothing to download
    if (size) memcpy(incoming, latest, size);
  } else if (path.length()) {
    size = downloadCover(path);
    // A failed download is retried at the next poll or event.
    if (!size) lastToken = "";
  }
  lastImage = size ? path : "";
  publish(track, size);
}

static bool needsDownload(const JsonDocument &doc) {
  const String path = doc["imageUrl"] | "";
  return (doc["playing"] | false) && path.length() && path != lastImage;
}

static void poll() {
  HTTPClient http;
  String url = displayUrl("");
  if (lastToken.length()) url += "&since=" + encode(lastToken);
  if (!open(http, fetchPlain, url)) {
    setStatus("endereço do servidor inválido");
    return;
  }
  const int code = http.GET();
  String body;
  if (code == HTTP_CODE_OK && http.getSize() <= (int)kMaxJson) {
    body = http.getString();
  }
  http.end();  // before the cover request, which may reuse the TLS client
  if (code != HTTP_CODE_OK && code != HTTP_CODE_NO_CONTENT) {
    reportFailure(code);
    return;
  }
  lastContactAt = millis();
  setStatus("consultando a cada " + String(config.interval) + " s");
  JsonDocument doc;
  if (body.length() && !deserializeJson(doc, body)) handle(doc);
}

enum class StreamEnd { kEnded, kUnsupported, kBusy, kFailed };

static StreamEnd stream() {
  HTTPClient http;
  if (!open(http, streamPlain, displayUrl("/events"))) return StreamEnd::kFailed;
  http.useHTTP10(true);  // no chunked framing: lines arrive as written
  http.addHeader("Accept", "text/event-stream");
  const int code = http.GET();
  if (code != HTTP_CODE_OK) {
    http.end();
    if (code == 404) {
      setStatus("sem SSE neste servidor (ou sem acesso)");
      return StreamEnd::kUnsupported;
    }
    reportFailure(code);
    return code == 503 ? StreamEnd::kBusy : StreamEnd::kFailed;
  }
  setStatus("conectado por SSE");
  WiFiClient *body = http.getStreamPtr();
  String line, data;
  bool isTrack = false;
  uint32_t lastByteAt = millis();
  while (!retryRequested && (body->connected() || body->available()) &&
         millis() - lastByteAt < kSilenceMs) {
    if (!body->available()) {
      vTaskDelay(pdMS_TO_TICKS(30));
      continue;
    }
    const char c = body->read();
    lastByteAt = lastContactAt = millis();
    if (c == '\r') continue;
    if (c != '\n') {
      if (line.length() < kMaxJson) line += c;
      continue;
    }
    if (line.startsWith("event:")) {
      isTrack = line.indexOf("track") > 0;
    } else if (line.startsWith("data:")) {
      data = line.substring(5);
    } else if (!line.length() && isTrack && data.length()) {
      JsonDocument doc;
      if (!deserializeJson(doc, data)) {
        // Over TLS the stream is closed first; the next one starts with the
        // same token, which handle() ignores.
        if (config.https && needsDownload(doc)) {
          http.end();
          secure.stop();
          handle(doc);
          // No token means the cover failed: wait instead of reconnecting at once.
          return lastToken.length() ? StreamEnd::kEnded : StreamEnd::kFailed;
        }
        handle(doc);
      }
      isTrack = false;
      data = "";
    }
    line = "";
  }
  http.end();
  return StreamEnd::kEnded;
}

static void waitFor(uint32_t ms) {
  for (uint32_t waited = 0; waited < ms && !retryRequested; waited += 100) {
    vTaskDelay(pdMS_TO_TICKS(100));
  }
}

static void run(void *) {
  uint32_t streamAfter = millis();
  for (;;) {
    if (retryRequested) {
      retryRequested = false;
      lastToken = lastImage = "";
      streamAfter = millis();
    }
    if (WiFi.status() != WL_CONNECTED) {
      setStatus("sem Wi-Fi");
      waitFor(1000);
      continue;
    }
    // A cover must not outlive a long loss of contact.
    if (lastImage.length() && millis() - lastContactAt > kOutageMs) {
      lastToken = lastImage = "";
      publish(CloudTrack(), 0);
    }
    if (config.transport != CLOUD_POLL &&
        (int32_t)(millis() - streamAfter) >= 0) {
      const StreamEnd result = stream();
      if (result == StreamEnd::kEnded) {
        waitFor(1000);
        continue;
      }
      streamAfter = millis() + (result == StreamEnd::kUnsupported ? 300000
                                : result == StreamEnd::kBusy     ? 60000
                                                              : 30000);
    }
    if (config.transport != CLOUD_SSE) poll();
    waitFor(config.interval * 1000UL);
  }
}

bool cloudEnabled() { return lock != nullptr; }

void cloudBegin() {
  const Settings &s = settings();
  if (!s.cloud || !s.server.length() || !s.profile.length()) return;
  config.server = s.server;
  config.profile = s.profile;
  config.token = s.token;
  config.transport = s.transport;
  config.interval = s.interval;
  config.https = s.server.startsWith("https://");
  latest = static_cast<uint8_t *>(ps_malloc(MAX_CLOUD_IMAGE_BYTES));
  incoming = static_cast<uint8_t *>(ps_malloc(MAX_CLOUD_IMAGE_BYTES));
  if (!latest || !incoming) return;
  secure.setCACertBundle(kRootBundle);
  lock = xSemaphoreCreateMutex();
  status = "conectando";
  xTaskCreatePinnedToCore(run, "cloud", 16 * 1024, nullptr, 1, nullptr, 0);
}

bool cloudTake(CloudTrack &track, uint8_t *image, size_t &size,
               bool &imageChanged) {
  if (!lock || !dirty) return false;
  xSemaphoreTake(lock, portMAX_DELAY);
  track = pending;
  imageChanged = latestSize != size ||
                 (latestSize && memcmp(image, latest, latestSize));
  if (imageChanged && latestSize) memcpy(image, latest, latestSize);
  size = latestSize;
  dirty = false;
  xSemaphoreGive(lock);
  return true;
}

String cloudStatus() {
  if (!lock) return "desativado";
  xSemaphoreTake(lock, portMAX_DELAY);
  String text = status;
  if (lastTrackAt) {
    text += " · última faixa há " + String((millis() - lastTrackAt) / 1000) + " s";
  }
  xSemaphoreGive(lock);
  return text;
}

void cloudRetry() { retryRequested = true; }
