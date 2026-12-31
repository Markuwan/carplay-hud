// iAP2 route guidance values (turn types, lanes) as WYHUD symbols and text.
#pragma once

#include <stddef.h>
#include <stdint.h>

#define HUDNAV_MAX_LANES 12
#define HUDNAV_MAX_ROAD  48
#define HUDNAV_NONE_U8   0xFF
#define HUDNAV_NONE_U32  0xFFFFFFFFu
#define HUDNAV_NO_ANGLE  (-128)

// iAP2 LaneInformationStatus
#define HUDNAV_LANE_NOT_GOOD  0
#define HUDNAV_LANE_GOOD      1
#define HUDNAV_LANE_PREFERRED 2

struct hudnav_lane {
    uint8_t status;
    int8_t angle_half_deg;
};

// WYHUD turn icon for an iAP2 ManeuverType (table in docs/hud-protocol.md).
// driving_side picks the U-turn direction.
uint16_t hudnav_icon(uint8_t maneuver_type, uint8_t driving_side);

// What to write before the road name when the arrow alone misleads, "" if nothing: the HUD has no
// slight left (shown as straight) and no keep left (shown as a full left turn).
const char *hudnav_hint(uint8_t t);

// Roundabout exit number 1-19 for ManeuverType 28-46, else 0.
int hudnav_roundabout_exit(uint8_t maneuver_type);

// WYHUD lane kinds (wyhud.h) for n lanes. The preferred lanes are marked
// recommended; with no preferred lane, the good ones are. Returns the count.
size_t hudnav_lane_kinds(const struct hudnav_lane *lanes, size_t n, uint8_t *out, size_t cap);
