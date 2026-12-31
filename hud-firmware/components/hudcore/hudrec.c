#include "hudrec.h"

#include <string.h>

#define MAGIC 0x43455248u  // "HREC"

struct head {
    uint32_t magic, count;
};

// The counter of a sector, 0 if there is nothing of ours in it.
static uint32_t count_of(const struct hudrec_flash *f, size_t sector)
{
    struct head h;
    if (f->read(sector * HUDREC_SECTOR, &h, sizeof(h)) != 0 || h.magic != MAGIC) return 0;
    return h.count == UINT32_MAX ? 0 : h.count;
}

// Calls out (if any) with the text of a sector and returns where it ends.
static size_t text_of(const struct hudrec_flash *f, size_t sector, void (*out)(const char *, size_t))
{
    char b[64];
    size_t pos = sizeof(struct head);
    while (pos < HUDREC_SECTOR) {
        size_t n = HUDREC_SECTOR - pos < sizeof(b) ? HUDREC_SECTOR - pos : sizeof(b);
        if (f->read(sector * HUDREC_SECTOR + pos, b, n) != 0) return HUDREC_SECTOR;
        const char *end = memchr(b, 0xFF, n);  // never part of UTF-8 text
        size_t len = end ? (size_t)(end - b) : n;
        if (out && len) out(b, len);
        pos += len;
        if (end) break;
    }
    return pos;
}

void hudrec_open(struct hudrec *r, const struct hudrec_flash *flash)
{
    *r = (struct hudrec){.flash = flash, .sector = flash->sectors - 1, .pos = HUDREC_SECTOR};
    for (size_t i = 0; i < flash->sectors; i++) {
        uint32_t c = count_of(flash, i);
        if (c > r->count) r->count = c, r->sector = i;
    }
    if (r->count) r->pos = text_of(flash, r->sector, NULL);
}

int hudrec_add(struct hudrec *r, const char *line)
{
    const struct hudrec_flash *f = r->flash;
    size_t n = strlen(line);
    if (n > HUDREC_SECTOR / 2) n = HUDREC_SECTOR / 2;
    if (r->pos + 1 + n > HUDREC_SECTOR) {
        size_t next = (r->sector + 1) % f->sectors;
        struct head h = {MAGIC, r->count + 1};
        if (f->erase(next * HUDREC_SECTOR) != 0 || f->write(next * HUDREC_SECTOR, &h, sizeof(h)) != 0)
            return -1;
        r->sector = next;
        r->count = h.count;
        r->pos = sizeof(h);
    }
    size_t off = r->sector * HUDREC_SECTOR + r->pos;
    if (f->write(off, "\n", 1) != 0 || f->write(off + 1, line, n) != 0) return -1;
    r->pos += 1 + n;
    return 0;
}

void hudrec_dump(const struct hudrec *r, void (*out)(const char *text, size_t n))
{
    for (size_t i = 1; i <= r->flash->sectors; i++) {
        size_t s = (r->sector + i) % r->flash->sectors;
        if (count_of(r->flash, s)) text_of(r->flash, s, out);
    }
}
