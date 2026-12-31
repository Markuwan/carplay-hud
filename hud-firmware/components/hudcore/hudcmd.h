// Manual test commands for the HUD, one line each (serial console):
//
//   turn ICON METERS [NEXT]   arrow ICON (number, see wyhud.h) and the distance
//   trip SECONDS METERS       time and distance left
//   text WORDS...             text line (UTF-8, converted like notifications)
//   cam METERS                speed camera symbol; 0 removes it
//   lanes L S S R* ...        lane arrows: S L R U SR or a number; * = recommended
//   blitzer MESSAGE           fake Blitzer.de PRO notification; no MESSAGE removes it
//   route                     real route from the CarPlay dongle (the default)
//   demo on | demo off        demo route on or off (off: manual frames are repeated)
//   wifi NAME PASSWORD        Wi-Fi of the CarPlay dongle, stored on the board
//   record                    print what the recorder kept (main/recorder.h)
//   help
#pragma once

#include <stddef.h>

#include "wyhud.h"

enum {
    HUDCMD_ERROR = -1,
    HUDCMD_FRAME,     // send pkt; it replaces the last frame in its slot
    HUDCMD_DEMO_ON,
    HUDCMD_DEMO_OFF,
    HUDCMD_ROUTE,
    HUDCMD_WIFI,      // name and password
    HUDCMD_BLITZER,   // arg: the message, "" to remove the fake notification
    HUDCMD_RECORD,
    HUDCMD_HELP,
};

// Slots: the last manual frame of each kind is repeated after "demo off".
enum { HUDCMD_SLOT_TURN, HUDCMD_SLOT_TRIP, HUDCMD_SLOT_TEXT, HUDCMD_SLOT_CAMERA,
       HUDCMD_SLOT_LANES, HUDCMD_SLOTS };

struct hudcmd {
    int kind;
    int slot;                     // HUDCMD_FRAME
    size_t len;                   // HUDCMD_FRAME
    char pkt[WYHUD_PACKET_MAX];   // HUDCMD_FRAME
    const char *arg;              // HUDCMD_BLITZER, points into the line
    char name[33];                // HUDCMD_WIFI
    char password[64];            // HUDCMD_WIFI
};

// Parses one line (no line end). Returns c->kind; HUDCMD_ERROR for unknown
// commands, bad numbers or frames that don't build. Empty lines are errors too.
int hudcmd_parse(const char *line, struct hudcmd *c);
