#include "hudroute.h"

#include <stdio.h>
#include <string.h>

#include "hudlang.h"
#include "hudtext.h"
#include "wyhud.h"

// iAP2 RouteGuidanceState
enum { ST_NONE = 0, ST_SET = 1, ST_ARRIVED = 2, ST_PROCEED = 6 };

struct param {
    uint16_t id;
    const uint8_t *v;
    size_t n;
};

// Next parameter from *b, or false at the end or if the rest is damaged.
static bool next_param(const uint8_t **b, size_t *n, struct param *p)
{
    if (*n < 4) return false;
    size_t len = (size_t)((*b)[0] << 8 | (*b)[1]);
    if (len < 4 || len > *n) return false;
    p->id = (uint16_t)((*b)[2] << 8 | (*b)[3]);
    p->v = *b + 4;
    p->n = len - 4;
    *b += len;
    *n -= len;
    return true;
}

// True if the parameters fill n exactly.
static bool well_formed(const uint8_t *b, size_t n)
{
    struct param p;
    while (next_param(&b, &n, &p)) {}
    return n == 0;
}

// Big-endian number; too large ones become the largest known value.
static uint32_t number(const struct param *p)
{
    uint64_t v = 0;
    for (size_t i = 0; i < p->n && i < 8; i++) v = v << 8 | p->v[i];
    return v < HUDNAV_NONE_U32 ? (uint32_t)v : HUDNAV_NONE_U32 - 1;
}

static void text(const struct param *p, char *out, size_t cap)
{
    size_t n = p->n < cap - 1 ? p->n : cap - 1;  // a cut UTF-8 letter is dropped by hudtext_ascii
    memcpy(out, p->v, n);
    out[n] = 0;
}

static void clear_route(struct hudroute *r)
{
    r->meters = r->trip_m = r->trip_s = HUDNAV_NONE_U32;
    r->road[0] = 0;
    r->current = r->following = r->lane_index = -1;
    r->lanes_on = false;
    memset(r->turns, 0, sizeof(r->turns));
    memset(r->lanes, 0, sizeof(r->lanes));
    r->turn_new = false;
}

static void set_state(struct hudroute *r, uint8_t state, uint32_t now)
{
    if (state != r->state) {
        r->state_ms = now;
        // A route starts: give the first turn and its distance time to arrive.
        if (state == ST_SET || state == ST_PROCEED) r->incomplete = false;
    }
    r->state = state;
    if (state == ST_NONE) clear_route(r);
}

static void on_update(struct hudroute *r, const uint8_t *b, size_t n, uint32_t now)
{
    struct param p;
    uint32_t old_meters = r->meters;
    int old_current = r->current;
    while (next_param(&b, &n, &p)) {
        if (!p.n && p.id != 13) continue;
        switch (p.id) {
        case 1: set_state(r, (uint8_t)number(&p), now); break;
        case 3: text(&p, r->road, sizeof(r->road)); break;
        case 6: r->trip_s = number(&p); break;
        case 7: r->trip_m = number(&p); break;
        case 10: r->meters = number(&p); break;
        case 13:  // turn numbers, the next one first
            r->current = p.n >= 2 ? p.v[0] << 8 | p.v[1] : -1;
            r->following = p.n >= 4 ? p.v[2] << 8 | p.v[3] : -1;
            break;
        case 16: r->lane_index = (int)number(&p); break;
        case 18: r->lanes_on = number(&p) != 0; break;
        default: break;
        }
    }
    if (r->current != old_current) {
        r->turn_new = old_current >= 0;
        r->turn_ms = now;
    }
    if (r->meters != old_meters) r->turn_new = false;
}

static int index_of(const uint8_t *b, size_t n)
{
    struct param p;
    while (next_param(&b, &n, &p))
        if (p.id == 1 && p.n == 2) return p.v[0] << 8 | p.v[1];
    return -1;
}

static struct hudroute_turn *find_turn(struct hudroute *r, int index)
{
    for (int i = 0; i < HUDROUTE_KEEP; i++)
        if (r->turns[i].used && r->turns[i].index == index) return &r->turns[i];
    return NULL;
}

static struct hudroute_lanes *find_lanes(struct hudroute *r, int index)
{
    for (int i = 0; i < HUDROUTE_KEEP; i++)
        if (r->lanes[i].used && r->lanes[i].index == index) return &r->lanes[i];
    return NULL;
}

static void on_turn(struct hudroute *r, const uint8_t *b, size_t n)
{
    struct param p;
    int index = index_of(b, n);
    if (index < 0) return;
    struct hudroute_turn *t = find_turn(r, index);
    if (!t) {
        // The oldest one goes, but none that is still ahead: after a reconnect the dongle sends its
        // stored turns in any order.
        for (int i = 0; i < HUDROUTE_KEEP && r->turns[r->turn_at % HUDROUTE_KEEP].used &&
                        r->turns[r->turn_at % HUDROUTE_KEEP].index >= r->current; i++) r->turn_at++;
        t = &r->turns[r->turn_at++ % HUDROUTE_KEEP];
    }
    *t = (struct hudroute_turn){.used = true, .index = (uint16_t)index, .type = HUDNAV_NONE_U8};
    while (next_param(&b, &n, &p)) {
        if (p.id == 3 && p.n) t->type = (uint8_t)number(&p);
        if (p.id == 4) text(&p, t->road, sizeof(t->road));
        if (p.id == 8 && p.n) t->side = (uint8_t)number(&p);
    }
}

static void on_lanes(struct hudroute *r, const uint8_t *b, size_t n)
{
    struct param p, q;
    int index = index_of(b, n);
    if (index < 0) return;
    struct hudroute_lanes *l = find_lanes(r, index);
    if (!l) {
        for (int i = 0; i < HUDROUTE_KEEP && r->lanes[r->lane_at % HUDROUTE_KEEP].used &&
                        r->lanes[r->lane_at % HUDROUTE_KEEP].index >= r->lane_index; i++) r->lane_at++;
        l = &r->lanes[r->lane_at++ % HUDROUTE_KEEP];
    }
    *l = (struct hudroute_lanes){.used = true, .index = (uint16_t)index};
    while (next_param(&b, &n, &p)) {
        if (p.id != 2 || l->count == HUDNAV_MAX_LANES) continue;
        // One lane: status (1), its directions (2, may repeat), the direction to take (3).
        struct hudnav_lane *lane = &l->lane[l->count++];
        *lane = (struct hudnav_lane){.angle_half_deg = HUDNAV_NO_ANGLE};
        const uint8_t *lb = p.v;
        size_t ln = p.n;
        bool take = false;
        while (next_param(&lb, &ln, &q)) {
            if (q.id == 1 && q.n) lane->status = (uint8_t)number(&q);
            if (q.n != 2 || (q.id != 2 && q.id != 3)) continue;
            int angle = (int16_t)(q.v[0] << 8 | q.v[1]);
            if (angle < -180 || angle > 180) continue;
            if (q.id == 3 || (!take && lane->angle_half_deg == HUDNAV_NO_ANGLE))
                lane->angle_half_deg = (int8_t)(angle / 2);
            if (q.id == 3) take = true;
        }
    }
}

void hudroute_init(struct hudroute *r)
{
    memset(r, 0, sizeof(*r));
    clear_route(r);
}

void hudroute_message(struct hudroute *r, const uint8_t *b, size_t n, uint32_t now)
{
    r->heard = true;
    r->heard_ms = now;
    if (n < 6 || b[0] != 0x40 || b[1] != 0x40 || (size_t)(b[2] << 8 | b[3]) != n) return;
    int id = b[4] << 8 | b[5];
    b += 6;
    n -= 6;
    if (!well_formed(b, n)) return;
    switch (id) {
    case 0x1D00: set_state(r, ST_NONE, now); break;  // the iPhone connected again or left
    case 0x5201: on_update(r, b, n, now); break;
    case 0x5202: on_turn(r, b, n); break;
    case 0x5204: on_lanes(r, b, n); break;
    default: break;
    }
}

static void build(struct hudroute *r, struct hudroute_view *v)
{
    const struct hudroute_turn *t = find_turn(r, r->current), *t2 = find_turn(r, r->following);
    *v = (struct hudroute_view){.active = true, .icon = WYHUD_ICON_STRAIGHT,
                                .type = t ? t->type : HUDNAV_NONE_U8,
                                .trip_s = r->trip_s, .trip_m = r->trip_m};
    // Without the distance the arrow would mean "turn now", so it stays straight.
    if (t && r->meters != HUDNAV_NONE_U32) {
        v->icon = hudnav_icon(t->type, t->side);
        v->meters = r->meters;
        if (t2) v->next_icon = hudnav_icon(t2->type, t2->side);
    }
    int exit = t ? hudnav_roundabout_exit(t->type) : 0;
    if (exit) snprintf(v->text, sizeof(v->text), TXT_ROUNDABOUT, exit);
    else hudtext_ascii(t && t->road[0] ? t->road : r->road, v->text, sizeof(v->text));
    const char *hint = t && r->meters != HUDNAV_NONE_U32 ? hudnav_hint(t->type) : "";
    if (*hint) {
        char road[sizeof(v->text)];
        memcpy(road, v->text, sizeof(road));
        snprintf(v->text, sizeof(v->text), "%s %.*s", hint, WYHUD_TEXT_MAX, road);
    }
    if (v->icon == WYHUD_ICON_ARRIVE && !v->text[0]) snprintf(v->text, sizeof(v->text), TXT_DESTINATION);

    const struct hudroute_lanes *l = r->lanes_on ? find_lanes(r, r->lane_index) : NULL;
    if (l) v->lane_count = hudnav_lane_kinds(l->lane, l->count, v->lanes, sizeof(v->lanes));
}

const struct hudroute_view *hudroute_view(struct hudroute *r, uint32_t now)
{
    if (r->heard && now - r->heard_ms > HUDROUTE_LOST_MS) {
        hudroute_init(r);  // dongle gone: also forgets the shown turn
        return &r->shown;
    }
    if (r->state == ST_ARRIVED) {
        if (now - r->state_ms > HUDROUTE_ARRIVED_MS) {
            r->shown.active = false;
        } else {
            r->shown = (struct hudroute_view){.active = true, .icon = WYHUD_ICON_ARRIVE};
            snprintf(r->shown.text, sizeof(r->shown.text), TXT_ARRIVED);
        }
        r->incomplete = false;
        return &r->shown;
    }
    bool on_route = r->state == ST_SET || r->state == ST_PROCEED;
    bool complete = on_route && r->meters != HUDNAV_NONE_U32 && find_turn(r, r->current);
    if (complete) {
        r->incomplete = false;
        if (r->turn_new && r->shown.active && now - r->turn_ms < HUDROUTE_NEW_TURN_MS)
            return &r->shown;
        build(r, &r->shown);
        return &r->shown;
    }
    if (!r->incomplete) {
        r->incomplete = true;
        r->incomplete_ms = now;
    }
    if (now - r->incomplete_ms >= HUDROUTE_HOLD_MS) {
        if (on_route) build(r, &r->shown);  // e.g. Google Maps before the car moves
        else r->shown.active = false;
    }
    return &r->shown;
}

void hudroute_frames(const struct hudroute_view *v, struct hudframes *f)
{
    hudframes_idle(f);
    if (!v->active) return;
    hudframes_set_turn(f, v->icon, v->meters, v->next_icon);
    if (v->trip_s != HUDNAV_NONE_U32 && v->trip_m != HUDNAV_NONE_U32)
        hudframes_set_trip(f, v->trip_s, v->trip_m);
    hudframes_set_text(f, v->text);
    hudframes_set_lanes(f, v->lanes, v->lane_count);
}
