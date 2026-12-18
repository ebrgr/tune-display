#include "screen.h"

#include <Arduino.h>
#include <string.h>
#include <time.h>

#include "config.h"
#include "panel.h"
#include "splash_image.h"

// 5x7 digits; each byte is one row, bit 4 is the leftmost pixel.
static const uint8_t kDigits[10][7] = {
    {0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E},
    {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E},
    {0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F},
    {0x1F, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0E},
    {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02},
    {0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E},
    {0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E},
    {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08},
    {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E},
    {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C},
};

static constexpr int kScale = 2;
static constexpr int kDigitWidth = 5 * kScale;
static constexpr int kDigitHeight = 7 * kScale;
static constexpr int kGap = 2;
static constexpr int kColonWidth = kScale;
// Four digits, one colon and four gaps.
static constexpr int kClockWidth = 4 * kDigitWidth + kColonWidth + 4 * kGap;

static uint8_t canvas[kPanelSize * kPanelSize * 4];
static int drawnMinute = -1;  // -1 forces the next clock draw

static void fill(int left, int top, int width, int height) {
  for (int y = top; y < top + height; y++) {
    for (int x = left; x < left + width; x++) {
      uint8_t *p = &canvas[(y * kPanelSize + x) * 4];
      p[0] = CLOCK_RED;
      p[1] = CLOCK_GREEN;
      p[2] = CLOCK_BLUE;
      p[3] = 255;
    }
  }
}

static void drawDigit(int digit, int left, int top) {
  for (int row = 0; row < 7; row++) {
    for (int column = 0; column < 5; column++) {
      if (kDigits[digit][row] & (0x10 >> column)) {
        fill(left + column * kScale, top + row * kScale, kScale, kScale);
      }
    }
  }
}

static void drawClock(int hour, int minute) {
  memset(canvas, 0, sizeof(canvas));  // black background
  int x = (kPanelSize - kClockWidth) / 2;
  const int y = (kPanelSize - kDigitHeight) / 2;
  drawDigit(hour / 10, x, y);
  x += kDigitWidth + kGap;
  drawDigit(hour % 10, x, y);
  x += kDigitWidth + kGap;
  fill(x, y + 3 * kScale - kScale, kColonWidth, kScale);
  fill(x, y + 5 * kScale - kScale, kColonWidth, kScale);
  x += kColonWidth + kGap;
  drawDigit(minute / 10, x, y);
  x += kDigitWidth + kGap;
  drawDigit(minute % 10, x, y);
  panelShow(canvas);
}

void screenSplash() { panelShow(kSplashImage); }

void screenStartClock() {
  configTzTime(CLOCK_TIMEZONE, CLOCK_NTP_SERVER_1, CLOCK_NTP_SERVER_2);
}

void screenLoop(bool imageShown) {
  if (imageShown) {
    drawnMinute = -1;  // redraw the clock as soon as the image goes away
    return;
  }
  if (millis() < SPLASH_SECONDS * 1000UL && drawnMinute < 0) return;

  const time_t now = time(nullptr);
  struct tm local;
  localtime_r(&now, &local);
  if (local.tm_year < 2024 - 1900) return;  // not synchronised yet
  const int minute = local.tm_hour * 60 + local.tm_min;
  if (minute == drawnMinute) return;
  drawnMinute = minute;
  drawClock(local.tm_hour, local.tm_min);
}
