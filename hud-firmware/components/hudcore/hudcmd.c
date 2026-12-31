#include "hudcmd.h"

#include <ctype.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "ancs.h"
#include "hudtext.h"

static const char *skip(const char *s)
{
    while (*s == ' ' || *s == '\t') s++;
    return s;
}

static int at_end_of_word(const char *s)
{
    return *s == 0 || *s == ' ' || *s == '\t';
}

// If s starts with the word w, returns the rest after it (spaces skipped).
static const char *word(const char *s, const char *w)
{
    size_t n = strlen(w);
    if (strncmp(s, w, n) != 0 || !at_end_of_word(s + n)) return NULL;
    return skip(s + n);
}

// Reads a decimal number at *s and moves *s past it and the spaces after it.
static int num(const char **s, uint32_t *v)
{
    if (!isdigit((unsigned char)**s)) return 0;
    char *end;
    unsigned long x = strtoul(*s, &end, 10);
    if (!at_end_of_word(end) || x > 0xFFFFFFFFul) return 0;
    *v = (uint32_t)x;
    *s = skip(end);
    return 1;
}

// One lane token like "L", "SR*" or "3". Returns 0xFF if it isn't one.
static uint8_t lane(const char *t, size_t n)
{
    uint8_t rec = 0;
    if (n && t[n - 1] == '*') rec = WYHUD_LANE_RECOMMENDED, n--;
    if (n == 1 && t[0] == 'S') return WYHUD_LANE_STRAIGHT | rec;
    if (n == 1 && t[0] == 'L') return WYHUD_LANE_LEFT | rec;
    if (n == 1 && t[0] == 'R') return WYHUD_LANE_RIGHT | rec;
    if (n == 1 && t[0] == 'U') return WYHUD_LANE_UTURN | rec;
    if (n == 2 && t[0] == 'S' && t[1] == 'R') return WYHUD_LANE_SLIGHT_RIGHT | rec;
    unsigned v = 0;
    if (!n || n > 2) return 0xFF;
    for (size_t i = 0; i < n; i++) {
        if (!isdigit((unsigned char)t[i])) return 0xFF;
        v = v * 10 + (unsigned)(t[i] - '0');
    }
    return v <= 0x0F ? (uint8_t)(v | rec) : 0xFF;
}

static int frame(struct hudcmd *c, int slot, size_t len)
{
    c->slot = slot;
    c->len = len;
    return c->kind = len ? HUDCMD_FRAME : HUDCMD_ERROR;
}

int hudcmd_parse(const char *line, struct hudcmd *c)
{
    const char *s = skip(line), *r;
    uint32_t a, b, d = 0;
    memset(c, 0, sizeof(*c));
    c->kind = HUDCMD_ERROR;

    if ((r = word(s, "turn"))) {
        if (!num(&r, &a) || !num(&r, &b) || (*r && !num(&r, &d)) || *r) return HUDCMD_ERROR;
        if (a > 0xFFFF || d > 0xFFFF) return HUDCMD_ERROR;
        return frame(c, HUDCMD_SLOT_TURN,
                     wyhud_turn((uint16_t)a, b, (uint16_t)d, c->pkt, sizeof(c->pkt)));
    }
    if ((r = word(s, "trip"))) {
        if (!num(&r, &a) || !num(&r, &b) || *r) return HUDCMD_ERROR;
        return frame(c, HUDCMD_SLOT_TRIP, wyhud_trip(a, b, c->pkt, sizeof(c->pkt)));
    }
    if ((r = word(s, "cam"))) {
        if (!num(&r, &a) || *r) return HUDCMD_ERROR;
        return frame(c, HUDCMD_SLOT_CAMERA, wyhud_camera(a, c->pkt, sizeof(c->pkt)));
    }
    if ((r = word(s, "text"))) {
        char ascii[ANCS_MESSAGE_MAX + 1];
        hudtext_ascii(r, ascii, sizeof(ascii));
        return frame(c, HUDCMD_SLOT_TEXT, wyhud_text(ascii, c->pkt, sizeof(c->pkt)));
    }
    if ((r = word(s, "lanes"))) {
        uint8_t l[12];
        size_t n = 0;
        while (*r) {
            size_t len = 0;
            while (!at_end_of_word(r + len)) len++;
            if (n == sizeof(l) || (l[n] = lane(r, len)) == 0xFF) return HUDCMD_ERROR;
            n++;
            r = skip(r + len);
        }
        return frame(c, HUDCMD_SLOT_LANES, wyhud_lanes(l, n, c->pkt, sizeof(c->pkt)));
    }
    if ((r = word(s, "blitzer"))) {
        c->arg = r;
        return c->kind = HUDCMD_BLITZER;
    }
    if ((r = word(s, "demo"))) {
        if (word(r, "on") && !*word(r, "on")) return c->kind = HUDCMD_DEMO_ON;
        if (word(r, "off") && !*word(r, "off")) return c->kind = HUDCMD_DEMO_OFF;
        return HUDCMD_ERROR;
    }
    if ((r = word(s, "route")) && !*r) return c->kind = HUDCMD_ROUTE;
    if ((r = word(s, "wifi"))) {  // a name with spaces is not supported
        size_t n = 0;
        while (!at_end_of_word(r + n)) n++;
        const char *pw = skip(r + n);
        size_t pn = strlen(pw);
        if (!n || n >= sizeof(c->name) || pn < 8 || pn >= sizeof(c->password)) return HUDCMD_ERROR;
        memcpy(c->name, r, n);
        memcpy(c->password, pw, pn);
        return c->kind = HUDCMD_WIFI;
    }
    if ((r = word(s, "record")) && !*r) return c->kind = HUDCMD_RECORD;
    if ((r = word(s, "help")) && !*r) return c->kind = HUDCMD_HELP;
    return HUDCMD_ERROR;
}
