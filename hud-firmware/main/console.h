// Serial console for manual HUD tests. Commands as in hudcmd.h, one per line,
// on UART0 (the USB port that also carries the log), e.g. from idf.py monitor.
#pragma once

#include <stdbool.h>

#include "ancs_client.h"
#include "hudframes.h"

// notif/removed: where a fake "blitzer" notification goes, like a real one.
void console_start(ancs_notif_cb notif, ancs_removed_cb removed);

enum console_mode {
    CONSOLE_ROUTE,   // real route from the dongle (default, or after "route")
    CONSOLE_DEMO,    // "demo on"
    CONSOLE_MANUAL,  // "demo off": only the frames typed in
};
enum console_mode console_mode(void);

// The last manual frame of each kind.
void console_frames(struct hudframes *f);
