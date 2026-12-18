#pragma once

// What the panel shows when no client image is on it: the icon after boot, then
// the time of day.
void screenSplash();

// Instructions for joining the setup network.
void screenSetup();

// Starts network time synchronisation; call once Wi-Fi is up.
void screenStartClock();

// Draws the clock when it is due. Pass true while a client image is shown.
void screenLoop(bool imageShown);
