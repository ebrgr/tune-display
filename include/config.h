#pragma once

#define DEVICE_NAME "tunedisplay"  // default: tunedisplay.local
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

// The icon stays at least this long after boot before the clock replaces it.
#define SPLASH_SECONDS 5

// POSIX time zone: UTC-3 without daylight saving time (America/Sao_Paulo).
#define CLOCK_TIMEZONE "<-03>3"
#define CLOCK_NTP_SERVER_1 "pool.ntp.org"
#define CLOCK_NTP_SERVER_2 "time.google.com"

// Digit colour of the idle clock.
#define CLOCK_RED 200
#define CLOCK_GREEN 200
#define CLOCK_BLUE 200
