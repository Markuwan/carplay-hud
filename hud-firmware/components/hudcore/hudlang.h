// Texts on the HUD. It shows 20 characters.
#pragma once

#ifdef ESP_PLATFORM
#include "sdkconfig.h"
#endif

#ifdef CONFIG_HUD_GERMAN
#define TXT_NO_ROUTE "Keine Route"
#define TXT_NO_DONGLE "Kein Dongle"
#define TXT_SLIGHT_LEFT "Leicht links"
#define TXT_KEEP_LEFT "Links halten"
#define TXT_ROUNDABOUT "Kreisel %d. Ausf."
#define TXT_DESTINATION "Ziel"
#define TXT_ARRIVED "Ziel erreicht"
#else
#define TXT_NO_ROUTE "No route"
#define TXT_NO_DONGLE "No dongle"
#define TXT_SLIGHT_LEFT "Slight left"
#define TXT_KEEP_LEFT "Keep left"
#define TXT_ROUNDABOUT "Roundabout exit %d"
#define TXT_DESTINATION "Destination"
#define TXT_ARRIVED "Arrived"
#endif
