#include "hudalert.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include "hudtext.h"

#ifdef ESP_PLATFORM
#include "sdkconfig.h"
#endif

#define SHOW_MS 6000
#define SHOW_MAX_MS 120000  // calls, and Blitzer messages without a distance

static int equals_nocase(const char *a, const char *b)
{
    while (*a && tolower((unsigned char)*a) == tolower((unsigned char)*b)) a++, b++;
    return *a == 0 && *b == 0;
}

static int contains_nocase(const char *s, const char *word)
{
    size_t n = strlen(word);
    for (; *s; s++) {
        size_t i = 0;
        while (i < n && s[i] && tolower((unsigned char)s[i]) == word[i]) i++;
        if (i == n) return 1;
    }
    return 0;
}

int hudalert_is_blitzer(const struct ancs_notif *n)
{
    return contains_nocase(n->app_id, "blitzer");
}

// "Blitzer-Anhänger" (a camera in a trailer), however it is joined or the ä is encoded.
static int is_trailer(const char *s, size_t len)
{
    char f[40];
    if (len >= sizeof(f)) return 0;
    memcpy(f, s, len);
    f[len] = 0;
    return contains_nocase(f, "blitzer") && contains_nocase(f, "anh") && contains_nocase(f, "nger");
}

#ifdef CONFIG_HUD_CAMERA_WARNINGS
#define CAMERA_WARNINGS 1
#else
#define CAMERA_WARNINGS 0  // forbidden while driving in some countries
#endif

// Unit after a number, case ignored: s[0..len) equals word.
static int unit_is(const char *s, size_t len, const char *word)
{
    if (strlen(word) != len) return 0;
    for (size_t i = 0; i < len; i++)
        if (tolower((unsigned char)s[i]) != word[i]) return 0;
    return 1;
}

// One field like "450 Meter", "80 m", "1,2 km" or "1.200 Meter" -> metres.
// Returns 0 if the field is not a distance.
static int field_meters(const char *s, size_t len, uint32_t *meters)
{
    uint32_t whole = 0, frac = 0, div = 1;
    size_t i = 0;
    if (!len || !isdigit((unsigned char)s[0])) return 0;
    for (; i < len && isdigit((unsigned char)s[i]); i++)
        if (whole < 100000) whole = whole * 10 + (uint32_t)(s[i] - '0');
    if (i < len && (s[i] == ',' || s[i] == '.')) {
        for (i++; i < len && isdigit((unsigned char)s[i]); i++)
            if (div < 1000) frac = frac * 10 + (uint32_t)(s[i] - '0'), div *= 10;
    }
    while (i < len && s[i] == ' ') i++;
    const char *u = s + i;
    size_t ulen = len - i;
    if (unit_is(u, ulen, "km")) {
        *meters = whole * 1000 + frac * 1000 / div;
    } else if (unit_is(u, ulen, "m") || unit_is(u, ulen, "meter") || unit_is(u, ulen, "meters")) {
        *meters = whole * div + frac;  // "1.200 Meter": the dot groups thousands
    } else {
        return 0;
    }
    if (*meters == 0) *meters = 1;  // 0 would clear the camera icon
    return 1;
}

// Blitzer.de PRO writes "Fester Blitzer • 50 km/h • 450 Meter" (seen 2026-12-08).
// Splits at " • ", puts the distance into *meters and the other fields, joined
// with spaces, into text. Returns 1 if there was a distance.
static int blitzer_parse(const char *msg, char *text, size_t cap, uint32_t *meters)
{
    static const char BULLET[] = "\xe2\x80\xa2";
    size_t len = 0;
    int found = 0;
    text[0] = 0;
    while (*msg) {
        const char *end = strstr(msg, BULLET);
        size_t n = end ? (size_t)(end - msg) : strlen(msg);
        const char *f = msg;
        msg = end ? end + strlen(BULLET) : msg + n;
        while (n && *f == ' ') f++, n--;
        while (n && f[n - 1] == ' ') n--;
        // Short names so "Blitzer 50 km/h" fits the 20 characters of the HUD.
        if (n == 14 && strncmp(f, "Fester Blitzer", 14) == 0) f = "Blitzer", n = 7;
        if (n == 15 && strncmp(f, "Mobiler Blitzer", 15) == 0) f = "Mobil", n = 5;
        if (is_trailer(f, n)) f = "Blitzer-Anh", n = 11;  // fits with "100 km/h"
        if (field_meters(f, n, meters)) {
            found = 1;
        } else if (n && len + n + 2 <= cap) {
            if (len) text[len++] = ' ';
            memcpy(text + len, f, n);
            len += n;
            text[len] = 0;
        }
    }
    return found;
}

uint32_t hudalert_camera_m(const struct ancs_notif *n)
{
    char text[ANCS_MESSAGE_MAX + 1];
    uint32_t meters = 0;
    if (!CAMERA_WARNINGS || !hudalert_is_blitzer(n)) return 0;
    return blitzer_parse(n->message[0] ? n->message : n->title, text, sizeof(text), &meters)
               ? meters
               : 0;
}

int hudalert_text(uint8_t category, const struct ancs_notif *n, char *out, size_t cap)
{
    const char *prefix;
    const char *text = n->title;

    if (strcmp(n->app_id, "io.robbie.HomeAssistant") == 0) {
        prefix = "";  // the title is chosen in Home Assistant, show it as it is
        if (!n->title[0]) text = n->message;
    } else if (hudalert_is_blitzer(n)) {
        if (!CAMERA_WARNINGS) return 0;
        // Status notice on app start, not a warning (seen 2026-12-08).
        if (equals_nocase(n->title, "App aktiv") || equals_nocase(n->title, "App active")) return 0;
        // The title is just the app name; the warning is in the message. With a
        // distance the camera icon shows it, so the text needs no "!".
        char fields[ANCS_MESSAGE_MAX + 1];
        uint32_t meters;
        int dist = blitzer_parse(n->message[0] ? n->message : n->title, fields, sizeof(fields),
                                 &meters);
        char ascii[ANCS_MESSAGE_MAX + 1];
        hudtext_ascii(fields, ascii, sizeof(ascii));
        snprintf(out, cap, "%s%s", dist ? "" : "! ", ascii);
        return 1;
    } else if (category == ANCS_CAT_INCOMING_CALL) {
        prefix = "CALL ";
    } else if (category == ANCS_CAT_SOCIAL) {
        prefix = "MSG ";
    } else {
        return 0;
    }

    char ascii[ANCS_MESSAGE_MAX + 1];
    hudtext_ascii(text, ascii, sizeof(ascii));
    snprintf(out, cap, "%s%s", prefix, ascii);
    return 1;
}

uint32_t hudalert_show_ms(uint8_t category, const struct ancs_notif *n)
{
    if (category != ANCS_CAT_INCOMING_CALL && !hudalert_is_blitzer(n)) return SHOW_MS;
    uint32_t m = hudalert_camera_m(n);
    // 8 m/s and 5 s on top
    return m && m < (SHOW_MAX_MS - 5000) / 125 ? m * 125 + 5000 : SHOW_MAX_MS;
}
