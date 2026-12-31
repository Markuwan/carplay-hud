// Which iPhone notifications go to the HUD text line, and with what text.
//
//   - Home Assistant (io.robbie.HomeAssistant):  title (or message if no title)
//   - Blitzer apps (app ID contains "blitzer"), only with CONFIG_HUD_CAMERA_WARNINGS: the message (or title if no message).
//     "Fester Blitzer • 50 km/h • 450 Meter" becomes "Fester Blitzer 50 km/h" plus
//     450 m for the camera icon; without a distance: "! " + the fields.
//     The status notice "App aktiv" posted when the app starts is not shown.
//   - incoming call:                            "CALL " + title (the caller)
//   - messaging (category Social):              "MSG " + title (the sender)
//   - everything else: not shown (still logged).
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "ancs.h"

// Returns 1 if a Blitzer app sent it.
int hudalert_is_blitzer(const struct ancs_notif *n);

// Returns 1 and writes ASCII text to out if the notification should be shown.
int hudalert_text(uint8_t category, const struct ancs_notif *n, char *out, size_t cap);

// Distance to a speed camera in a Blitzer warning, in metres; 0 if none.
uint32_t hudalert_camera_m(const struct ancs_notif *n);

// The longest time to show the alert, in ms. It goes earlier when the iPhone removes the
// notification: calls when answered, declined or ended, Blitzer warnings when the camera is
// passed or a nearer warning follows. Blitzer sometimes removes a warning late, so one with a
// distance stays only as long as that distance takes at about 30 km/h.
uint32_t hudalert_show_ms(uint8_t category, const struct ancs_notif *n);
