#pragma once
#include <Arduino.h>

// Downloads an http:// file into buffer. Returns a short error code, or nullptr
// with size set. Blocks for at most about timeoutMs per network step.
const char *fetchImage(const String &url, uint8_t *buffer, size_t capacity,
                       size_t &size, uint32_t timeoutMs);
