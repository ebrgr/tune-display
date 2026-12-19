#pragma once
#include <Arduino.h>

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

// Downloads an http:// file into buffer. Returns a short error code, or nullptr
// with size set. Blocks for at most about timeoutMs per network step.
const char *fetchImage(const String &url, uint8_t *buffer, size_t capacity,
                       size_t &size, uint32_t timeoutMs);
