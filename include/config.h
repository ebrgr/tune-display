#pragma once

#define DEVICE_NAME "tunedisplay"  // default: tunedisplay.local
#define FIRMWARE_VERSION "0.3.0"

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

// Largest accepted file, uploaded or downloaded. Two buffers of this size live
// in PSRAM; 256 KB holds roughly 120 to 450 frames of 64x64 animation.
#define MAX_IMAGE_BYTES (256 * 1024)

// Brightness of the clock when dimming is on.
#define DEFAULT_IDLE_BRIGHTNESS 5

// An image sent without "duration" is removed after this long (0 = never), so a
// client that never sends DELETE does not leave a cover up for good.
#define DEFAULT_EXPIRE_MINUTES 15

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

// Cloud mode. A 64x64 cover from TuneTrail is a few KB.
#define MAX_CLOUD_IMAGE_BYTES (32 * 1024)
// Safety net if the server stops answering: the cover leaves after the track.
#define CLOUD_GRACE_SECONDS 15
#define CLOUD_AUTO 0  // events, falling back to polling
#define CLOUD_SSE 1
#define CLOUD_POLL 2
#define DEFAULT_CLOUD_INTERVAL 5

// The settings page: user name "admin", password chosen on first use.
#define MIN_PASSWORD_LENGTH 6
