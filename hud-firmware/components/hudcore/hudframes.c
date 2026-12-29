#include "hudframes.h"

#include <string.h>

#include "hudlang.h"

void hudframes_set_turn(struct hudframes *f, uint16_t icon, uint32_t meters, uint16_t next_icon)
{
    f->len[HUDCMD_SLOT_TURN] =
        wyhud_turn(icon, meters, next_icon, f->pkt[HUDCMD_SLOT_TURN], WYHUD_PACKET_MAX);
}

void hudframes_set_trip(struct hudframes *f, uint32_t seconds_left, uint32_t meters_left)
{
    f->len[HUDCMD_SLOT_TRIP] =
        wyhud_trip(seconds_left, meters_left, f->pkt[HUDCMD_SLOT_TRIP], WYHUD_PACKET_MAX);
}

void hudframes_set_text(struct hudframes *f, const char *ascii)
{
    size_t n = wyhud_text(ascii, f->pkt[HUDCMD_SLOT_TEXT], WYHUD_PACKET_MAX);
    // An empty text can't be sent, and the HUD would keep the old one.
    if (!n) n = wyhud_text("-", f->pkt[HUDCMD_SLOT_TEXT], WYHUD_PACKET_MAX);
    f->len[HUDCMD_SLOT_TEXT] = n;
}

void hudframes_set_camera(struct hudframes *f, uint32_t meters)
{
    f->len[HUDCMD_SLOT_CAMERA] =
        wyhud_camera(meters, f->pkt[HUDCMD_SLOT_CAMERA], WYHUD_PACKET_MAX);
}

void hudframes_set_lanes(struct hudframes *f, const uint8_t *lanes, size_t n)
{
    static const uint8_t none = WYHUD_LANE_EMPTY;
    f->len[HUDCMD_SLOT_LANES] =
        wyhud_lanes(n ? lanes : &none, n ? n : 1, f->pkt[HUDCMD_SLOT_LANES], WYHUD_PACKET_MAX);
}

void hudframes_idle(struct hudframes *f)
{
    hudframes_set_turn(f, WYHUD_ICON_STRAIGHT, 0, 0);
    hudframes_set_trip(f, 0, 0);
    hudframes_set_text(f, TXT_NO_ROUTE);
    hudframes_set_camera(f, 0);
    hudframes_set_lanes(f, NULL, 0);
}

void hudframes_connected(struct hudframes_sender *s, uint32_t now_ms)
{
    hudframes_idle(&s->last);  // so without a route nothing is sent
    s->refresh_at = now_ms;
}

unsigned hudframes_due(struct hudframes_sender *s, const struct hudframes *f, unsigned live,
                       uint32_t now_ms)
{
    unsigned due = 0;
    int refresh = (int32_t)(now_ms - s->refresh_at) >= 0;
    if (refresh) s->refresh_at = now_ms + HUDFRAMES_REFRESH_MS;
    for (int i = 0; i < HUDCMD_SLOTS; i++) {
        if (!f->len[i]) continue;
        int changed = f->len[i] != s->last.len[i] || memcmp(f->pkt[i], s->last.pkt[i], f->len[i]);
        if (changed || (refresh && (live >> i & 1))) due |= 1u << i;
    }
    return due;
}

void hudframes_sent(struct hudframes_sender *s, const struct hudframes *f, int slot)
{
    s->last.len[slot] = f->len[slot];
    memcpy(s->last.pkt[slot], f->pkt[slot], f->len[slot]);
}
