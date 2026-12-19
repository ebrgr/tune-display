#pragma once
#include <Arduino.h>

// Allocates the upload buffer and starts the HTTP server on port 80, with the
// image API and the settings page.
// openAccess skips the page password (setup mode entered with the BOOT button).
bool apiBegin(bool setupMode, const String &networks, bool openAccess);
void apiLoop();

// True while an image sent by a client is on the panel.
bool apiHasImage();
