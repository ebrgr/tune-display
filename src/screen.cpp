#include "screen.h"

#include <Arduino.h>
#include <string.h>
#include <time.h>

#include "config.h"
#include "panel.h"
#include "settings.h"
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
      p[0] = settings().red;
      p[1] = settings().green;
      p[2] = settings().blue;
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

// 3x5 glyphs for the few characters the setup screen needs.
struct Glyph {
  char symbol;
  uint8_t rows[5];
};
static const Glyph kGlyphs[] = {
    {'A', {2, 5, 7, 5, 5}}, {'D', {6, 5, 5, 5, 6}}, {'E', {7, 4, 6, 4, 7}},
    {'F', {7, 4, 6, 4, 4}}, {'I', {7, 2, 2, 2, 7}}, {'L', {4, 4, 4, 4, 7}},
    {'N', {6, 5, 5, 5, 5}}, {'P', {6, 5, 6, 4, 4}}, {'S', {3, 4, 2, 1, 6}},
    {'T', {7, 2, 2, 2, 2}}, {'U', {5, 5, 5, 5, 7}}, {'W', {5, 5, 7, 7, 5}},
    {'Y', {5, 5, 2, 2, 2}}, {'-', {0, 0, 7, 0, 0}}, {'.', {0, 0, 0, 0, 2}},
    {'0', {7, 5, 5, 5, 7}}, {'1', {2, 6, 2, 2, 7}}, {'2', {7, 1, 7, 4, 7}},
    {'4', {5, 5, 7, 1, 1}}, {'6', {7, 4, 7, 5, 7}}, {'8', {7, 5, 7, 5, 7}},
    {'9', {7, 5, 7, 1, 7}},
};

static void drawText(const char *text, int top) {
  int x = (kPanelSize - (int)strlen(text) * 4 + 1) / 2;
  for (; *text; text++, x += 4) {
    for (const Glyph &glyph : kGlyphs) {
      if (glyph.symbol != *text) continue;
      for (int row = 0; row < 5; row++) {
        for (int column = 0; column < 3; column++) {
          if (glyph.rows[row] & (4 >> column)) {
            fill(x + column, top + row, 1, 1);
          }
        }
      }
    }
  }
}

void screenSetup() {
  memset(canvas, 0, sizeof(canvas));
  drawText("WI-FI", 8);
  drawText("TUNEDISPLAY", 22);
  drawText("-SETUP", 30);
  drawText("192.168.4.1", 46);
  panelShow(canvas);
}

void screenSplash() { panelShow(kSplashImage); }

void screenStartClock() {
  configTzTime(settings().timezone.c_str(), CLOCK_NTP_SERVER_1,
               CLOCK_NTP_SERVER_2);
}

void screenLoop(bool imageShown) {
  if (imageShown) {
    drawnMinute = -1;  // redraw the clock as soon as the image goes away
    return;
  }
  if (millis() < settings().splashSeconds * 1000UL && drawnMinute < 0) return;

  const time_t now = time(nullptr);
  struct tm local;
  localtime_r(&now, &local);
  if (local.tm_year < 2024 - 1900) return;  // not synchronised yet
  const int minute = local.tm_hour * 60 + local.tm_min;
  if (minute == drawnMinute) return;
  drawnMinute = minute;
  drawClock(local.tm_hour, local.tm_min);
}
