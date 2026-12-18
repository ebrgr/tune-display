#pragma once
#include <Arduino.h>

#include "panel.h"

static constexpr int kMaxSide = 1000;  // largest source image accepted by URL

// Area average of the centre square of a source image into 64x64, fed one pixel
// at a time so that PNG and JPEG never need the whole picture in memory.
struct Shrink {
  uint32_t sum[kPanelSize * kPanelSize][3];
  uint16_t count[kPanelSize * kPanelSize];
  int left, top, side;
};

void addPixel(Shrink &shrink, int x, int y, uint16_t rgb565);
Shrink *newShrink(int width, int height);  // in PSRAM; release with free()
void showShrunk(const Shrink &shrink);     // stops any animation and shows it

// One file per decoder: their headers clash. Return a short error or nullptr.
const char *showPng(const uint8_t *data, size_t size);
const char *showJpeg(const uint8_t *data, size_t size);
