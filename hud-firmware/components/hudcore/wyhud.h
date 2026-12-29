// Packet builder for the C1 / WYHUD ("Wiiyii") Bluetooth head-up display.
//
// Protocol facts from the ClearHUD README and source (github.com/Jondude1/ClearHUD).
// Turns, distance, text and trip checked on a real HUD (2026-12-16).
//
// On the wire a packet is ASCII: "^" + base64(frame) + "$".
// frame = 31 30 | sum_hi sum_lo | 07 | cmd | payload
// sum   = 16-bit sum of every frame byte except the two sum bytes.
// Numbers in the payload are big-endian u16.
#pragma once

#include <stddef.h>
#include <stdint.h>

#define WYHUD_CMD_TURN   1
#define WYHUD_CMD_CAMERA 3
#define WYHUD_CMD_LANES  4
#define WYHUD_CMD_TEXT   6
#define WYHUD_CMD_TRIP   9

// Turn icons, checked one by one on a real HUD (2026-12-16, numbers 0-255).
// There is no slight left and no roundabout symbol. Every number not listed
// here (0, 1, 4, 9, 10, 17, 18, 20, ...) shows the straight arrow. 21-28
// repeat left, right, straight, U-turn left/right with the same pictures.
#define WYHUD_ICON_LEFT            2
#define WYHUD_ICON_RIGHT           3
#define WYHUD_ICON_SLIGHT_RIGHT    5
#define WYHUD_ICON_SHARP_LEFT      6
#define WYHUD_ICON_SHARP_RIGHT     7
#define WYHUD_ICON_UTURN_LEFT      8
#define WYHUD_ICON_STRAIGHT        9
#define WYHUD_ICON_KEEP_RIGHT     11  // fork: stem up, branch to the upper right
#define WYHUD_ICON_MERGE          12  // two roads from below join into one
#define WYHUD_ICON_PARKING        13  // P with a car
#define WYHUD_ICON_TOLL           14  // yen sign over a hand
#define WYHUD_ICON_ARRIVE         15  // checkered flag
#define WYHUD_ICON_TUNNEL         16
#define WYHUD_ICON_UTURN_RIGHT    19

// Lane kinds (low bits); OR with WYHUD_LANE_RECOMMENDED for the lane to take.
// Real HUD (2026-12-16): the row shows only if at least one lane is recommended.
// 11 draws like left; 8, 12, 14 like right; every other unknown kind is straight.
// There are no combined arrows (straight-or-left) and no slight left.
#define WYHUD_LANE_STRAIGHT     0
#define WYHUD_LANE_LEFT         1
#define WYHUD_LANE_RIGHT        3
#define WYHUD_LANE_UTURN        5
#define WYHUD_LANE_SLIGHT_RIGHT 8     // drawn the same as right
#define WYHUD_LANE_EMPTY        0x0F
#define WYHUD_LANE_RECOMMENDED  0x80

#define WYHUD_TEXT_MAX   20  // characters the HUD shows (24 sent: cut after 20, 2026-12-16)
#define WYHUD_PACKET_MAX 80  // longest packet these builders make, with room to spare

// Each builder writes one packet into out (not NUL-terminated) and returns its
// length, or 0 if it doesn't fit or there is nothing to send.

size_t wyhud_frame(uint8_t cmd, const uint8_t *payload, size_t n, char *out, size_t cap);

// Next turn and the distance to it. next_icon 0 means "same as icon".
size_t wyhud_turn(uint16_t icon, uint32_t meters, uint16_t next_icon, char *out, size_t cap);

// Remaining trip time and distance.
size_t wyhud_trip(uint32_t seconds_left, uint32_t meters_left, char *out, size_t cap);

// Text line. Takes ASCII (see hudtext.h), trims to WYHUD_TEXT_MAX and spaces.
// Returns 0 for empty text.
size_t wyhud_text(const char *ascii, char *out, size_t cap);

// Speed camera ahead; meters 0 clears it.
size_t wyhud_camera(uint32_t meters, char *out, size_t cap);

// Up to 12 lanes; unused slots are sent as empty. n 0 returns 0.
size_t wyhud_lanes(const uint8_t *lanes, size_t n, char *out, size_t cap);
