// Holds new notifications back briefly and drops replays.
//
// After a reconnect or an iPhone restart, iOS sends every stored notification
// again, often without the "pre-existing" flag (seen 2026-12-08: 30+ in half a
// second, 20 s after the restart). Real notifications rarely come 3 per second.
//
// So new notifications are collected until the iPhone has been quiet for
// ANCS_BATCH_SETTLE_MS (the caller runs that timer). Then:
//   - fewer than ANCS_BURST_MIN in the batch: fetch them all
//   - ANCS_BURST_MIN or more, or the batch overflowed: a replay, drop them all
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define ANCS_BATCH_SETTLE_MS 300
#define ANCS_BURST_MIN 3
#define ANCS_BATCH_MAX 8

struct ancs_batch_item {
    uint32_t uid;
    uint8_t category;
    uint8_t flags;
};

struct ancs_batch {
    struct ancs_batch_item item[ANCS_BATCH_MAX];
    int n;
    int seen;  // all added, including those that didn't fit
};

void ancs_batch_add(struct ancs_batch *b, uint32_t uid, uint8_t category, uint8_t flags);

// The iPhone removed uid before the batch settled. Returns true if it was held.
// A removed one still counts toward the burst size.
bool ancs_batch_remove(struct ancs_batch *b, uint32_t uid);

// Called once the iPhone has been quiet for ANCS_BATCH_SETTLE_MS. Copies the
// items to fetch into out (room for ANCS_BATCH_MAX) and returns their number,
// 0 for a replay. *seen gets the batch size. Empties the batch.
int ancs_batch_settle(struct ancs_batch *b, struct ancs_batch_item *out, int *seen);
