// Texts on the HUD. It shows 20 characters.
#pragma once

#ifdef ESP_PLATFORM
#include "sdkconfig.h"
#endif

// In front of the road: the HUD has no symbol for a slight left or keep left, and its text line
// shows neither arrow characters nor a backslash.
#define TXT_BEAR_LEFT "<-"

#ifdef CONFIG_HUD_GERMAN
#define TXT_NO_ROUTE "Keine Route"
#define TXT_NO_DONGLE "Kein Dongle"
#define TXT_ROUNDABOUT "Kreisel %d. Ausf."
#define TXT_DESTINATION "Ziel"
#define TXT_ARRIVED "Ziel erreicht"
#else
#define TXT_NO_ROUTE "No route"
#define TXT_NO_DONGLE "No dongle"
#define TXT_ROUNDABOUT "Roundabout exit %d"
#define TXT_DESTINATION "Destination"
#define TXT_ARRIVED "Arrived"
#endif
