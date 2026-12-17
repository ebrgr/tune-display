#pragma once

#define DEVICE_NAME "tune-display"
#define FIRMWARE_VERSION "0.1.0"

// Panel brightness in percent. USB power is limited, so start low.
#define DEFAULT_ACTIVE_BRIGHTNESS 30
#define MAX_BRIGHTNESS 50

// Largest accepted image, as in the compatible local API.
#define MAX_IMAGE_BYTES (768 * 1024)

// Extra time after the track duration before the panel is cleared.
#define CLEAR_GRACE_SECONDS 5

// Set to 1 to show the boot test pattern until the first image arrives.
#define SHOW_TEST_PATTERN 1
