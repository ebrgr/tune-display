#pragma once

#define DEVICE_NAME "tune-display"
#define FIRMWARE_VERSION "0.1.0"

// Panel brightness in percent. USB power is limited, so start low.
#define DEFAULT_ACTIVE_BRIGHTNESS 30
#define MAX_BRIGHTNESS 50

// The driver lowers colour depth if needed to keep at least this refresh rate.
#define PANEL_MIN_REFRESH_HZ 120

// Signal timing. A broken or ghosting first row usually means one of these needs
// changing; a picture shifted by one column means PANEL_CLOCK_PHASE is wrong.
#define PANEL_CLOCK_PHASE false
#define PANEL_LATCH_BLANKING 2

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
