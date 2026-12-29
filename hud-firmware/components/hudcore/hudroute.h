// Route guidance for the HUD, from the iPhone's own iAP2 messages (0x5201 route update, 0x5202 turn,
// 0x5204 lanes). The CarPlay dongle passes them on unchanged, see docs/how-it-works.md.
//
// What the rules below are for, from two recorded drives (Google Maps and ABRP):
//   - ABRP is silent for up to 30 s while nothing changes, so silence alone doesn't end a route.
//     The dongle sends a sign of life every 5 s.
//   - During a reroute there is "no route" for up to a second, and turn numbers start at 0 again.
//   - A new turn comes up to 73 ms before its distance, with the old turn's distance.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "hudframes.h"
#include "hudnav.h"

#define HUDROUTE_KEEP 32           // turns and lane sets remembered
#define HUDROUTE_LOST_MS 15000     // nothing from the dongle, not even a sign of life
#define HUDROUTE_HOLD_MS 5000      // keep the last turn during a reroute
#define HUDROUTE_NEW_TURN_MS 300   // wait this long for the new turn's distance
#define HUDROUTE_ARRIVED_MS 30000  // show "Arrived"

struct hudroute_turn {
    bool used;
    uint16_t index;
    uint8_t type;  // iAP2 ManeuverType
    uint8_t side;
    char road[HUDNAV_MAX_ROAD + 1];
};

struct hudroute_lanes {
    bool used;
    uint16_t index;
    uint8_t count;
    struct hudnav_lane lane[HUDNAV_MAX_LANES];
};

// What the driver should see.
struct hudroute_view {
    bool active;
    uint16_t icon, next_icon;  // next_icon 0: not known
    uint8_t type;              // iAP2 ManeuverType, for the log
    uint32_t meters;           // to the turn
    uint32_t trip_s, trip_m;   // HUDNAV_NONE_U32: not known
    size_t lane_count;
    uint8_t lanes[HUDNAV_MAX_LANES];  // WYHUD lane kinds
    char text[HUDNAV_MAX_ROAD + 1];   // ASCII
};

struct hudroute {
    uint8_t state;  // iAP2 RouteGuidanceState
    uint32_t meters, trip_m, trip_s;
    char road[HUDNAV_MAX_ROAD + 1];  // the road the car is on
    int current, following;          // turn numbers, -1 = none
    int lane_index;
    bool lanes_on;
    struct hudroute_turn turns[HUDROUTE_KEEP];
    struct hudroute_lanes lanes[HUDROUTE_KEEP];
    unsigned turn_at, lane_at;

    bool heard;             // anything from the dongle yet
    uint32_t heard_ms;      // last message or sign of life
    uint32_t state_ms;      // last change of state
    bool turn_new;          // the distance may still be the old turn's
    uint32_t turn_ms;
    bool incomplete;        // turn or distance missing
    uint32_t incomplete_ms;
    struct hudroute_view shown;
};

void hudroute_init(struct hudroute *r);

// One message from the dongle, or n 0 for a sign of life. Damaged messages are ignored.
void hudroute_message(struct hudroute *r, const uint8_t *b, size_t n, uint32_t now_ms);

// Call it about every 100 ms.
const struct hudroute_view *hudroute_view(struct hudroute *r, uint32_t now_ms);

// All five packets for a view; an inactive one gives hudframes_idle().
void hudroute_frames(const struct hudroute_view *v, struct hudframes *f);
