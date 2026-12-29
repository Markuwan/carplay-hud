// Apple Notification Center Service (ANCS): message formats only, no Bluetooth.
// Spec: Apple "ANCS Specification" (developer.apple.com).
//
// Flow: the iPhone notifies "Notification Source" (8 bytes) for each new
// notification. We write a "Get Notification Attributes" command to the
// Control Point. The answer arrives on "Data Source", possibly split over
// several BLE packets, so the parser says when it has all of it.
#pragma once

#include <stddef.h>
#include <stdint.h>

#define ANCS_EVENT_ADDED    0
#define ANCS_EVENT_MODIFIED 1
#define ANCS_EVENT_REMOVED  2

#define ANCS_FLAG_SILENT      0x01
#define ANCS_FLAG_IMPORTANT   0x02
#define ANCS_FLAG_PREEXISTING 0x04

#define ANCS_CAT_OTHER         0
#define ANCS_CAT_INCOMING_CALL 1
#define ANCS_CAT_MISSED_CALL   2
#define ANCS_CAT_VOICEMAIL     3
#define ANCS_CAT_SOCIAL        4
#define ANCS_CAT_SCHEDULE      5
#define ANCS_CAT_EMAIL         6
#define ANCS_CAT_NEWS          7
#define ANCS_CAT_HEALTH        8
#define ANCS_CAT_FINANCE       9
#define ANCS_CAT_LOCATION     10
#define ANCS_CAT_ENTERTAINMENT 11

// Longest title and message we ask the iPhone for, in bytes.
#define ANCS_TITLE_MAX   64
#define ANCS_MESSAGE_MAX 160
#define ANCS_APPID_MAX   64

struct ancs_source {
    uint8_t event;
    uint8_t flags;
    uint8_t category;
    uint8_t count;
    uint32_t uid;
};

struct ancs_notif {
    uint32_t uid;
    char app_id[ANCS_APPID_MAX + 1];
    char title[ANCS_TITLE_MAX + 1];
    char message[ANCS_MESSAGE_MAX + 1];
};

// Returns 0, or -1 if the packet is shorter than 8 bytes.
int ancs_parse_source(const uint8_t *d, size_t n, struct ancs_source *out);

// Builds "Get Notification Attributes" for app ID, title and message.
// Returns the length, or 0 if cap is too small.
size_t ancs_attr_request(uint32_t uid, uint8_t *out, size_t cap);

#define ANCS_PARSE_MORE  0   // valid so far, wait for the next packet
#define ANCS_PARSE_DONE  1   // all three attributes are in out
#define ANCS_PARSE_ERROR (-1)

// Parses the collected Data Source bytes of one answer.
int ancs_parse_attrs(const uint8_t *d, size_t n, struct ancs_notif *out);

const char *ancs_category_name(uint8_t category);
