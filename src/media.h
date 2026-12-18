#pragma once
#include <Arduino.h>

// Decoding and playback of the image on the panel: WebP (static or animated),
// and PNG/JPEG for images fetched by URL. On failure the functions return a
// short error code and leave the current picture untouched.

// Checks an uploaded file: a 64x64 WebP, static or animated.
const char *mediaProbeUpload(const uint8_t *data, size_t size);

// Shows a file accepted by mediaProbeUpload. An animation keeps reading data,
// which must stay unchanged until the next mediaShow or mediaStop.
const char *mediaShow(const uint8_t *data, size_t size);

// Shows a downloaded image of any size, centre-cropped and scaled to 64x64.
const char *mediaShowScaled(const uint8_t *data, size_t size);

void mediaStop();

// Advances the animation, if one is playing.
void mediaLoop();

// MIME type of a WebP, PNG or JPEG file.
const char *mediaType(const uint8_t *data, size_t size);
