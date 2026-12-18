// HUB75 output through the ESP32-S3 parallel peripheral and DMA. The refresh
// rate stays high at full colour depth, and brightness is applied by the output
// enable timing, so dimming does not cost colour levels.
#include "panel.h"

#include <Arduino.h>
#include <ESP32-HUB75-MatrixPanel-I2S-DMA.h>
#include <string.h>

#include "config.h"

static MatrixPanel_I2S_DMA *matrix = nullptr;

static uint8_t frame[kPanelSize * kPanelSize * 4];
static bool hasFrame = false;
static int brightness = DEFAULT_ACTIVE_BRIGHTNESS;

static uint8_t dutyFromPercent(int percent) { return percent * 255 / 100; }

// Draws into the back buffer and swaps. Alpha is blended over black, which is
// what an unlit LED shows.
static void draw() {
  matrix->clearScreen();
  if (hasFrame) {
    for (int y = 0; y < kPanelSize; y++) {
      for (int x = 0; x < kPanelSize; x++) {
        const uint8_t *p = &frame[(y * kPanelSize + x) * 4];
        // Quarter turns, clockwise, to match how the panel is mounted.
        int px = x, py = y;
        for (int turn = 0; turn < PANEL_ROTATION; turn++) {
          const int previous = px;
          px = kPanelSize - 1 - py;
          py = previous;
        }
        matrix->drawPixelRGB888(px, py, p[0] * p[3] / 255, p[1] * p[3] / 255,
                                p[2] * p[3] / 255);
      }
    }
  }
  matrix->flipDMABuffer();
}

bool panelBegin() {
  // Matrix Portal ESP32-S3 wiring: R1 G1 B1 R2 G2 B2, A to E, LAT, OE, CLK.
  HUB75_I2S_CFG::i2s_pins pins = {42, 41, 40, 38, 39, 37, 45,
                                  36, 48, 35, 21, 47, 14, 2};
  HUB75_I2S_CFG config(kPanelSize, kPanelSize, 1, pins);
  config.double_buff = true;
  config.clkphase = PANEL_CLOCK_PHASE;
  config.latch_blanking = PANEL_LATCH_BLANKING;
  config.min_refresh_rate = PANEL_MIN_REFRESH_HZ;
  matrix = new MatrixPanel_I2S_DMA(config);
  if (!matrix->begin()) return false;
  matrix->setBrightness8(dutyFromPercent(brightness));
  return true;
}

void panelShow(const uint8_t *rgba) {
  memcpy(frame, rgba, sizeof(frame));
  hasFrame = true;
  draw();
}

void panelClear() {
  hasFrame = false;
  draw();
}

// Red, green, blue and white quadrants: shows colour order and orientation.
void panelTestPattern() {
  for (int y = 0; y < kPanelSize; y++) {
    for (int x = 0; x < kPanelSize; x++) {
      uint8_t *p = &frame[(y * kPanelSize + x) * 4];
      bool right = x >= kPanelSize / 2, bottom = y >= kPanelSize / 2;
      p[0] = (!right && !bottom) || (right && bottom) ? 255 : 0;
      p[1] = (right && !bottom) || (right && bottom) ? 255 : 0;
      p[2] = (!right && bottom) || (right && bottom) ? 255 : 0;
      p[3] = 255;
    }
  }
  hasFrame = true;
  draw();
}

void panelSetBrightness(int percent) {
  brightness = constrain(percent, 1, MAX_BRIGHTNESS);
  matrix->setBrightness8(dutyFromPercent(brightness));
}

int panelBrightness() { return brightness; }
