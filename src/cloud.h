#pragma once
#include <Arduino.h>

// Asks a TuneTrail server what a profile is playing, by Server-Sent Events or
// polling, in its own task so that the API and animations never wait.

// Starts the task when cloud mode is configured.
void cloudBegin();
bool cloudEnabled();

struct CloudTrack {
  bool playing = false;
  String metadata;        // JSON: trackName, artistName, albumName, ...
  uint32_t startedAt = 0; // Unix time, 0 if unknown
  uint32_t duration = 0;  // seconds, 0 if unknown
};

// True when there is news. image/size is the caller's slot (capacity
// MAX_CLOUD_IMAGE_BYTES): it is updated, and imageChanged set, when the cover
// differs; size becomes 0 when the track has none.
bool cloudTake(CloudTrack &track, uint8_t *image, size_t &size,
               bool &imageChanged);

// One line for the settings page, in Portuguese.
String cloudStatus();

// Reconnects now and fetches the current state again.
void cloudRetry();
