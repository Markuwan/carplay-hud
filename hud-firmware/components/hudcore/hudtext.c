#include "hudtext.h"

#include <stdint.h>
#include <string.h>

struct map {
    uint16_t cp;
    const char *ascii;
};

// German, Polish and common Western letters, plus typography iOS likes to use.
static const struct map MAP[] = {
    {0x00A0, " "},  {0x00C4, "Ae"}, {0x00D6, "Oe"}, {0x00DC, "Ue"}, {0x00DF, "ss"},
    {0x00E4, "ae"}, {0x00F6, "oe"}, {0x00FC, "ue"},
    {0x00C0, "A"},  {0x00C1, "A"},  {0x00C2, "A"},  {0x00C7, "C"},  {0x00C8, "E"},
    {0x00C9, "E"},  {0x00CA, "E"},  {0x00CB, "E"},  {0x00CD, "I"},  {0x00CE, "I"},
    {0x00D1, "N"},  {0x00D3, "O"},  {0x00D4, "O"},  {0x00DA, "U"},  {0x00DB, "U"},
    {0x00E0, "a"},  {0x00E1, "a"},  {0x00E2, "a"},  {0x00E7, "c"},  {0x00E8, "e"},
    {0x00E9, "e"},  {0x00EA, "e"},  {0x00EB, "e"},  {0x00ED, "i"},  {0x00EE, "i"},
    {0x00EF, "i"},  {0x00F1, "n"},  {0x00F3, "o"},  {0x00F4, "o"},  {0x00FA, "u"},
    {0x00FB, "u"},  {0x00FD, "y"},
    // Polish
    {0x0104, "A"},  {0x0105, "a"},  {0x0106, "C"},  {0x0107, "c"},  {0x0118, "E"},
    {0x0119, "e"},  {0x0141, "L"},  {0x0142, "l"},  {0x0143, "N"},  {0x0144, "n"},
    {0x015A, "S"},  {0x015B, "s"},  {0x0179, "Z"},  {0x017A, "z"},  {0x017B, "Z"},
    {0x017C, "z"},
    // Czech and neighbours, for road names near the border
    {0x010C, "C"},  {0x010D, "c"},  {0x011A, "E"},  {0x011B, "e"},  {0x0158, "R"},
    {0x0159, "r"},  {0x0160, "S"},  {0x0161, "s"},  {0x016E, "U"},  {0x016F, "u"},
    {0x017D, "Z"},  {0x017E, "z"},
    // Typography
    {0x2010, "-"},  {0x2011, "-"},  {0x2012, "-"},  {0x2013, "-"},  {0x2014, "-"},
    {0x2018, "'"},  {0x2019, "'"},  {0x201A, "'"},  {0x201C, "\""}, {0x201D, "\""},
    {0x201E, "\""}, {0x2026, "..."}, {0x2022, "*"}, {0x20AC, "EUR"},
};

static int invisible(uint32_t cp)
{
    return (cp >= 0x200B && cp <= 0x200F) || (cp >= 0x202A && cp <= 0x202E) ||
           (cp >= 0x2066 && cp <= 0x2069) || cp == 0xFEFF || (cp >= 0xFE00 && cp <= 0xFE0F) ||
           cp >= 0x1F000;  // emoji and other symbols
}

size_t hudtext_ascii(const char *utf8, char *out, size_t cap)
{
    if (!cap) return 0;
    const uint8_t *s = (const uint8_t *)utf8;
    size_t o = 0;

    while (*s) {
        uint32_t cp;
        int n;
        if (*s < 0x80) { cp = *s; n = 1; }
        else if ((*s & 0xE0) == 0xC0) { cp = *s & 0x1F; n = 2; }
        else if ((*s & 0xF0) == 0xE0) { cp = *s & 0x0F; n = 3; }
        else if ((*s & 0xF8) == 0xF0) { cp = *s & 0x07; n = 4; }
        else { s++; continue; }  // stray continuation byte

        int ok = 1;
        for (int i = 1; i < n; i++) {
            if ((s[i] & 0xC0) != 0x80) { ok = 0; n = i; break; }  // also stops at NUL
            cp = (cp << 6) | (s[i] & 0x3F);
        }
        s += n;
        if (!ok) continue;

        const char *rep = NULL;
        char one[2] = {0, 0};
        if (cp == '\n' || cp == '\r' || cp == '\t') rep = " ";
        else if (cp < 0x20 || cp == 0x7F) continue;
        else if (cp < 0x80) { one[0] = (char)cp; rep = one; }
        else if (invisible(cp)) continue;
        else {
            rep = "?";
            for (size_t i = 0; i < sizeof(MAP) / sizeof(MAP[0]); i++)
                if (MAP[i].cp == cp) { rep = MAP[i].ascii; break; }
        }

        size_t len = strlen(rep);
        if (o + len >= cap) break;
        memcpy(out + o, rep, len);
        o += len;
    }
    out[o] = 0;
    return o;
}
