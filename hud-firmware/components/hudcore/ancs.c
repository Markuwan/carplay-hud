#include "ancs.h"

#include <string.h>

#define CMD_GET_NOTIF_ATTRS 0
#define ATTR_APP_ID  0
#define ATTR_TITLE   1
#define ATTR_MESSAGE 3

static uint32_t le32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

int ancs_parse_source(const uint8_t *d, size_t n, struct ancs_source *out)
{
    if (n < 8) return -1;
    out->event = d[0];
    out->flags = d[1];
    out->category = d[2];
    out->count = d[3];
    out->uid = le32(&d[4]);
    return 0;
}

size_t ancs_attr_request(uint32_t uid, uint8_t *out, size_t cap)
{
    const uint8_t req[] = {
        CMD_GET_NOTIF_ATTRS,
        (uint8_t)uid, (uint8_t)(uid >> 8), (uint8_t)(uid >> 16), (uint8_t)(uid >> 24),
        ATTR_APP_ID,
        ATTR_TITLE, ANCS_TITLE_MAX & 0xFF, ANCS_TITLE_MAX >> 8,
        ATTR_MESSAGE, ANCS_MESSAGE_MAX & 0xFF, ANCS_MESSAGE_MAX >> 8,
    };
    if (cap < sizeof(req)) return 0;
    memcpy(out, req, sizeof(req));
    return sizeof(req);
}

static void copy_text(char *dst, size_t dst_max, const uint8_t *src, size_t n)
{
    if (n > dst_max) n = dst_max;
    memcpy(dst, src, n);
    dst[n] = 0;
}

int ancs_parse_attrs(const uint8_t *d, size_t n, struct ancs_notif *out)
{
    if (n == 0) return ANCS_PARSE_MORE;
    if (d[0] != CMD_GET_NOTIF_ATTRS) return ANCS_PARSE_ERROR;
    if (n < 5) return ANCS_PARSE_MORE;

    memset(out, 0, sizeof(*out));
    out->uid = le32(&d[1]);
    unsigned seen = 0;
    size_t i = 5;

    while (seen != 0x7) {
        if (i + 3 > n) return ANCS_PARSE_MORE;
        uint8_t id = d[i];
        size_t len = d[i + 1] | (size_t)d[i + 2] << 8;
        i += 3;
        if (i + len > n) return ANCS_PARSE_MORE;
        switch (id) {
        case ATTR_APP_ID:
            copy_text(out->app_id, ANCS_APPID_MAX, &d[i], len);
            seen |= 1;
            break;
        case ATTR_TITLE:
            copy_text(out->title, ANCS_TITLE_MAX, &d[i], len);
            seen |= 2;
            break;
        case ATTR_MESSAGE:
            copy_text(out->message, ANCS_MESSAGE_MAX, &d[i], len);
            seen |= 4;
            break;
        default:
            return ANCS_PARSE_ERROR;  // we never ask for other attributes
        }
        i += len;
    }
    return ANCS_PARSE_DONE;
}

const char *ancs_category_name(uint8_t category)
{
    static const char *const names[] = {
        "Other", "IncomingCall", "MissedCall", "Voicemail", "Social", "Schedule",
        "Email", "News", "Health", "Finance", "Location", "Entertainment",
    };
    return category < sizeof(names) / sizeof(names[0]) ? names[category] : "Unknown";
}
