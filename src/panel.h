#pragma once
#include <stdint.h>

constexpr int kPanelSize = 64;

// Starts the HUB75 matrix; false when the driver rejects the setup.
bool panelBegin();

// Keeps a copy of a 64x64 RGBA frame and draws it at the current brightness.
void panelShow(const uint8_t *rgba);

void panelClear();
void panelTestPattern();

// Brightness in percent, capped at MAX_BRIGHTNESS; redraws the current frame.
void panelSetBrightness(int percent);
int panelBrightness();
