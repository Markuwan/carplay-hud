#include "wyhud.h"

#include <string.h>

static const char B64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static size_t b64(const uint8_t *in, size_t n, char *out)
{
    size_t o = 0;
    for (size_t i = 0; i < n; i += 3) {
        uint32_t v = (uint32_t)in[i] << 16;
        if (i + 1 < n) v |= (uint32_t)in[i + 1] << 8;
        if (i + 2 < n) v |= in[i + 2];
        out[o++] = B64[(v >> 18) & 0x3F];
        out[o++] = B64[(v >> 12) & 0x3F];
        out[o++] = i + 1 < n ? B64[(v >> 6) & 0x3F] : '=';
        out[o++] = i + 2 < n ? B64[v & 0x3F] : '=';
    }
    return o;
}

size_t wyhud_frame(uint8_t cmd, const uint8_t *payload, size_t n, char *out, size_t cap)
{
    uint8_t raw[64];
    if (n > sizeof(raw) - 6) return 0;
    size_t len = 6 + n;
    if (cap < 2 + 4 * ((len + 2) / 3)) return 0;

    raw[0] = 0x31;
    raw[1] = 0x30;
    raw[4] = 0x07;
    raw[5] = cmd;
    if (n) memcpy(&raw[6], payload, n);
    uint32_t sum = 0x31 + 0x30;
    for (size_t i = 4; i < len; i++) sum += raw[i];
    raw[2] = (uint8_t)(sum >> 8);
    raw[3] = (uint8_t)sum;

    out[0] = '^';
    size_t o = 1 + b64(raw, len, out + 1);
    out[o++] = '$';
    return o;
}

static void put16(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 8);
    p[1] = (uint8_t)v;
}

size_t wyhud_turn(uint16_t icon, uint32_t meters, uint16_t next_icon, char *out, size_t cap)
{
    uint8_t p[9];
    put16(&p[0], icon);
    put16(&p[2], meters & 0xFFFF);
    p[4] = 1;
    put16(&p[5], meters >> 16);
    put16(&p[7], next_icon ? next_icon : icon);
    return wyhud_frame(WYHUD_CMD_TURN, p, sizeof(p), out, cap);
}

size_t wyhud_trip(uint32_t seconds_left, uint32_t meters_left, char *out, size_t cap)
{
    // Round half up, like ClearHUD (Kotlin roundToInt), then clamp.
    uint32_t minutes = (seconds_left + 30) / 60;
    if (minutes > 255 * 60 + 59) minutes = 255 * 60 + 59;
    uint32_t tenths = (meters_left + 50) / 100;
    if (tenths > 0xFFFF) tenths = 0xFFFF;
    uint8_t p[4] = {(uint8_t)(minutes / 60), (uint8_t)(minutes % 60)};
    put16(&p[2], tenths);
    return wyhud_frame(WYHUD_CMD_TRIP, p, sizeof(p), out, cap);
}

size_t wyhud_text(const char *ascii, char *out, size_t cap)
{
    while (*ascii == ' ') ascii++;
    size_t n = 0;
    while (n < WYHUD_TEXT_MAX && ascii[n]) n++;
    while (n && ascii[n - 1] == ' ') n--;
    if (!n) return 0;
    uint8_t p[1 + WYHUD_TEXT_MAX];
    p[0] = (uint8_t)n;
    memcpy(&p[1], ascii, n);
    return wyhud_frame(WYHUD_CMD_TEXT, p, 1 + n, out, cap);
}

size_t wyhud_camera(uint32_t meters, char *out, size_t cap)
{
    uint8_t p[3] = {0, 0, 0};
    if (meters) {
        p[0] = 1;
        put16(&p[1], meters > 0xFFFF ? 0xFFFF : meters);
    }
    return wyhud_frame(WYHUD_CMD_CAMERA, p, sizeof(p), out, cap);
}

size_t wyhud_lanes(const uint8_t *lanes, size_t n, char *out, size_t cap)
{
    if (!n) return 0;
    uint8_t p[12];
    for (size_t i = 0; i < sizeof(p); i++) p[i] = i < n ? lanes[i] : WYHUD_LANE_EMPTY;
    return wyhud_frame(WYHUD_CMD_LANES, p, sizeof(p), out, cap);
}
