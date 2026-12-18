#include "panel.h"

#include <Adafruit_Protomatter.h>
#include <string.h>

#include "config.h"

// Pin map from the Protomatter "simple" example, Matrix Portal ESP32-S3 branch.
static uint8_t rgbPins[] = {42, 41, 40, 38, 39, 37};
static uint8_t addrPins[] = {45, 36, 48, 35, 21};  // five lines for 64 rows
static constexpr uint8_t kClockPin = 2;
static constexpr uint8_t kLatchPin = 47;
static constexpr uint8_t kOePin = 14;

static Adafruit_Protomatter matrix(kPanelSize, PANEL_BIT_DEPTH, 1, rgbPins, 5, addrPins,
                                   kClockPin, kLatchPin, kOePin, true);

static uint8_t frame[kPanelSize * kPanelSize * 4];
static bool hasFrame = false;
static int brightness = DEFAULT_ACTIVE_BRIGHTNESS;

// Protomatter has no global brightness, so scale each channel while drawing.
// Alpha is blended over black, which is what an unlit LED shows.
static void draw() {
  matrix.fillScreen(0);
  if (hasFrame) {
    for (int y = 0; y < kPanelSize; y++) {
      for (int x = 0; x < kPanelSize; x++) {
        const uint8_t *p = &frame[(y * kPanelSize + x) * 4];
        uint32_t scale = (uint32_t)p[3] * brightness;
        uint8_t r = p[0] * scale / (255 * 100);
        uint8_t g = p[1] * scale / (255 * 100);
        uint8_t b = p[2] * scale / (255 * 100);
        matrix.drawPixel(x, y, matrix.color565(r, g, b));
      }
    }
  }
  matrix.show();
}

bool panelBegin() {
  if (matrix.begin() != PROTOMATTER_OK) return false;
  matrix.setRotation(PANEL_ROTATION);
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

// Red, green, blue and white quadrants: shows colour order and a missing
// address line (half of the panel repeating or staying dark).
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
  draw();
}

int panelBrightness() { return brightness; }
