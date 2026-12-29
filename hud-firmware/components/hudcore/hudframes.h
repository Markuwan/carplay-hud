// The packets the HUD should show right now, one per kind, and which of them to send.
//
// A packet goes out when it changed, and again every HUDFRAMES_REFRESH_MS while it is live
// (the HUD wants a refresh).
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "hudcmd.h"

#define HUDFRAMES_REFRESH_MS 2000  // ClearHUD refreshes every 2 s
#define HUDFRAMES_ALL ((1u << HUDCMD_SLOTS) - 1)

struct hudframes {
    size_t len[HUDCMD_SLOTS];  // 0 = nothing to send for this kind
    char pkt[HUDCMD_SLOTS][WYHUD_PACKET_MAX];
};

struct hudframes_sender {
    struct hudframes last;  // what the HUD has
    uint32_t refresh_at;
};

void hudframes_set_turn(struct hudframes *f, uint16_t icon, uint32_t meters, uint16_t next_icon);
void hudframes_set_trip(struct hudframes *f, uint32_t seconds_left, uint32_t meters_left);
void hudframes_set_text(struct hudframes *f, const char *ascii);
void hudframes_set_camera(struct hudframes *f, uint32_t meters);  // 0: no camera
void hudframes_set_lanes(struct hudframes *f, const uint8_t *lanes, size_t n);  // n 0: no lanes

// No route: straight arrow with 0 m (the HUD has no command to remove the arrow),
// "No route", no lanes, no camera.
void hudframes_idle(struct hudframes *f);

// The HUD has just connected and shows nothing of ours.
void hudframes_connected(struct hudframes_sender *s, uint32_t now_ms);

// Bit mask of the slots to send now. live: slots that also need the refresh.
unsigned hudframes_due(struct hudframes_sender *s, const struct hudframes *f, unsigned live,
                       uint32_t now_ms);
void hudframes_sent(struct hudframes_sender *s, const struct hudframes *f, int slot);
