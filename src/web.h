#pragma once
#include <WebServer.h>

// Rejects requests a browser sends on behalf of another site. Clients that are
// not browsers send no Origin header and pass.
bool sameOrigin(WebServer &server);

// Settings page and firmware update. In setup mode every unknown address leads
// to the page, so phones open it as a captive portal.
void webRegister(WebServer &server, bool setupMode, const String &networks,
                 bool openAccess);

// True after a change that only takes effect on restart.
bool webRestartPending();
