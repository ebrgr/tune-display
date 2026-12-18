#pragma once

// Allocates the upload buffer and starts the HTTP server on port 80.
bool apiBegin();
void apiLoop();

// True while an image sent by a client is on the panel.
bool apiHasImage();
