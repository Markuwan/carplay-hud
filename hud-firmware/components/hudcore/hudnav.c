#include "hudnav.h"

#include "hudlang.h"
#include "wyhud.h"

uint16_t hudnav_icon(uint8_t t, uint8_t driving_side)
{
    switch (t) {
    case 1: case 13: case 20: case 22: case 52:
        return WYHUD_ICON_LEFT;
    case 2: case 21:
        return WYHUD_ICON_RIGHT;
    case 50: case 53:
        return WYHUD_ICON_SLIGHT_RIGHT;
    case 8: case 14: case 23:
        return WYHUD_ICON_KEEP_RIGHT;
    case 9:
        return WYHUD_ICON_MERGE;
    case 47:
        return WYHUD_ICON_SHARP_LEFT;
    case 48:
        return WYHUD_ICON_SHARP_RIGHT;
    case 4: case 18: case 26:
        return driving_side == 1 ? WYHUD_ICON_UTURN_RIGHT : WYHUD_ICON_UTURN_LEFT;
    case 10: case 12: case 24: case 25: case 27:
        return WYHUD_ICON_ARRIVE;
    default:
        // 5 continue, 11 proceed to route, roundabouts and 49 slight left (no HUD symbol, the text
        // line says it), ferries, unknown
        return WYHUD_ICON_STRAIGHT;
    }
}

const char *hudnav_hint(uint8_t t)
{
    switch (t) {
    case 13: case 22: case 49: case 52: return TXT_BEAR_LEFT;
    default: return "";
    }
}

int hudnav_roundabout_exit(uint8_t t)
{
    return t >= 28 && t <= 46 ? t - 27 : 0;
}

// Lane angle in degrees, positive to the right (seen on real routes, 2026-12-26).
static uint8_t lane_kind(int8_t half_deg)
{
    if (half_deg == HUDNAV_NO_ANGLE) return WYHUD_LANE_STRAIGHT;
    int deg = half_deg * 2;
    int mag = deg < 0 ? -deg : deg;
    if (mag <= 22) return WYHUD_LANE_STRAIGHT;
    if (mag > 157) return WYHUD_LANE_UTURN;
    if (deg < 0) return WYHUD_LANE_LEFT;  // the HUD has no slight left
    return mag <= 67 ? WYHUD_LANE_SLIGHT_RIGHT : WYHUD_LANE_RIGHT;
}

size_t hudnav_lane_kinds(const struct hudnav_lane *lanes, size_t n, uint8_t *out, size_t cap)
{
    if (n > cap) n = cap;
    int any_preferred = 0;
    for (size_t i = 0; i < n; i++) {
        if (lanes[i].status == HUDNAV_LANE_PREFERRED) any_preferred = 1;
    }
    uint8_t take = any_preferred ? HUDNAV_LANE_PREFERRED : HUDNAV_LANE_GOOD;
    for (size_t i = 0; i < n; i++) {
        out[i] = lane_kind(lanes[i].angle_half_deg);
        if (lanes[i].status == take) out[i] |= WYHUD_LANE_RECOMMENDED;
    }
    return n;
}
