/* Adds route guidance to an iAP2 IdentificationInformation message (0x1D01). Pure code, also tested on the PC. */
#define RG_COMPONENT 5001
typedef unsigned char u8;
typedef unsigned int u32;

static u32 be16(const u8 *p) { return p[0] << 8 | p[1]; }
static void put16(u8 *p, u32 v) { p[0] = v >> 8; p[1] = v; }

/* Component: id 5001, name "HUD", road names of 20 characters, 3 maneuvers, 3 lane sets. */
static const u8 rg_component[] = {
    0, 42, 0, 30,
    0, 6, 0, 0, RG_COMPONENT >> 8, RG_COMPONENT & 255,
    0, 8, 0, 1, 'H', 'U', 'D', 0,
    0, 6, 0, 2, 0, 20,
    0, 6, 0, 4, 0, 20,
    0, 6, 0, 6, 0, 3,
    0, 6, 0, 8, 0, 3,
};

/* StartRouteGuidanceUpdates: component 5001, with app name and "app supports it" */
static const u8 rg_start[] = {
    0x40, 0x40, 0, 20, 0x52, 0x00,
    0, 6, 0, 0, RG_COMPONENT >> 8, RG_COMPONENT & 255,
    0, 4, 0, 1,
    0, 4, 0, 2,
};

/* Returns the new length, or 0 if the message must go out unchanged. */
static u32 add_route_guidance(const u8 *in, u32 len, u8 *out, u32 max) {
    u32 pos, o = 6, i, comp = sizeof rg_component;
    int lists = 0, done = 0;
    if (len < 6 || be16(in) != 0x4040 || be16(in + 2) != len || be16(in + 4) != 0x1d01) return 0;
    if (len + comp + 10 > max || len + comp + 10 > 0xffff) return 0;
    for (i = 0; i < 6; i++) out[i] = in[i];
    for (pos = 6; pos <= len;) {
        u32 plen = 0, id = 0xffff;
        if (pos < len) {
            if (len - pos < 4) return 0;
            plen = be16(in + pos);
            id = be16(in + pos + 2);
            if (plen < 4 || plen > len - pos) return 0;
            if (id == 30) return 0; /* the car asks for it itself */
        }
        if (!done && id > 30) {
            for (i = 0; i < comp; i++) out[o + i] = rg_component[i];
            o += comp;
            done = 1;
        }
        if (pos == len) break;
        for (i = 0; i < plen; i++) out[o + i] = in[pos + i];
        if (id == 6) { /* messages we send */
            put16(out + o, plen + 4);
            put16(out + o + plen, 0x5200);
            put16(out + o + plen + 2, 0x5203);
            o += 4;
            lists |= 1;
        } else if (id == 7) { /* messages we want */
            put16(out + o, plen + 6);
            put16(out + o + plen, 0x5201);
            put16(out + o + plen + 2, 0x5202);
            put16(out + o + plen + 4, 0x5204);
            o += 6;
            lists |= 2;
        }
        o += plen;
        pos += plen;
    }
    if (lists != 3) return 0;
    put16(out + 2, o);
    return o;
}
