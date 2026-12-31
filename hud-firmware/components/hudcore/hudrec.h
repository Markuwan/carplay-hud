// A ring of text lines in flash, so that a problem seen on the road can be read later at the desk.
// It survives a power cut; the oldest lines are overwritten.
//
// Each sector starts with a magic word and a counter, then every line as '\n' + text. A line cut off
// by a power loss therefore ends at the next one.
#pragma once

#include <stddef.h>
#include <stdint.h>

#define HUDREC_SECTOR 4096

struct hudrec_flash {
    size_t sectors;
    // Offsets are from the start of the area; all return 0 if it worked.
    int (*read)(size_t off, void *to, size_t n);
    int (*write)(size_t off, const void *from, size_t n);
    int (*erase)(size_t off);  // one sector, to 0xFF
};

struct hudrec {
    const struct hudrec_flash *flash;
    uint32_t count;  // of the newest sector, 0 = nothing recorded yet
    size_t sector, pos;
};

// Finds the end of what is already recorded.
void hudrec_open(struct hudrec *r, const struct hudrec_flash *flash);

// Adds a line. Returns 0 if it worked.
int hudrec_add(struct hudrec *r, const char *line);

// Hands everything to out, oldest first, in pieces.
void hudrec_dump(const struct hudrec *r, void (*out)(const char *text, size_t n));
