#include "fetch.h"

#include <HTTPClient.h>

// Collects the response body; HTTPClient removes any chunked framing.
class BufferSink : public Stream {
 public:
  BufferSink(uint8_t *data, size_t capacity)
      : data_(data), capacity_(capacity) {}
  size_t write(uint8_t byte) override { return write(&byte, 1); }
  size_t write(const uint8_t *bytes, size_t length) override {
    if (length > capacity_ - size_) {
      full_ = true;
      return 0;  // makes writeToStream give up
    }
    memcpy(data_ + size_, bytes, length);
    size_ += length;
    return length;
  }
  int available() override { return 0; }
  int read() override { return -1; }
  int peek() override { return -1; }
  void flush() override {}
  size_t size() const { return size_; }
  bool full() const { return full_; }

 private:
  uint8_t *data_;
  size_t capacity_;
  size_t size_ = 0;
  bool full_ = false;
};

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
