#include "fetch.h"

#include <HTTPClient.h>

const char *fetchImage(const String &url, uint8_t *buffer, size_t capacity,
                       size_t &size, uint32_t timeoutMs) {
  size = 0;
  if (!url.startsWith("http://")) return "only_http_urls";
  HTTPClient http;
  http.setConnectTimeout(timeoutMs);
  http.setTimeout(timeoutMs);
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  if (!http.begin(url)) return "invalid_url";
  const char *error = nullptr;
  if (http.GET() != HTTP_CODE_OK) {
    error = "download_failed";
  } else if (http.getSize() > (int)capacity) {
    error = "image_too_large";
  } else {
    BufferSink sink(buffer, capacity);
    const int written = http.writeToStream(&sink);
    if (sink.full()) {
      error = "image_too_large";
    } else if (written <= 0) {
      error = "download_failed";
    } else {
      size = sink.size();
    }
  }
  http.end();
  return error;
}
