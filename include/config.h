#pragma once

#define DEVICE_NAME "tune-display"
#define FIRMWARE_VERSION "0.1.0"

// Panel brightness in percent. USB power is limited, so start low.
#define DEFAULT_ACTIVE_BRIGHTNESS 30
#define MAX_BRIGHTNESS 50

// Colour bits per channel (1-6). Brightness is applied to the pixel values, so
// a low depth turns dark tones black. More bits lower the refresh rate.
#define PANEL_BIT_DEPTH 6

// Quarter turns (0-3) to match how the panel is mounted.
#define PANEL_ROTATION 1

// Largest accepted image. A static 64x64 WebP holds 16 KB of raw pixels, so
// this leaves ample room for headers and colour profiles. Two buffers of this
// size live in PSRAM. Animation support would need a larger limit.
#define MAX_IMAGE_BYTES (64 * 1024)

// Extra time after the track duration before the panel is cleared.
#define CLEAR_GRACE_SECONDS 5

// Set to 1 to show the boot test pattern until the first image arrives.
#define SHOW_TEST_PATTERN 1
