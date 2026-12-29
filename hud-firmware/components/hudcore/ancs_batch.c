#include "ancs_batch.h"

#include <string.h>

void ancs_batch_add(struct ancs_batch *b, uint32_t uid, uint8_t category, uint8_t flags)
{
    b->seen++;
    if (b->n < ANCS_BATCH_MAX) b->item[b->n++] = (struct ancs_batch_item){uid, category, flags};
}

bool ancs_batch_remove(struct ancs_batch *b, uint32_t uid)
{
    for (int i = 0; i < b->n; i++) {
        if (b->item[i].uid != uid) continue;
        memmove(&b->item[i], &b->item[i + 1], (size_t)(b->n - i - 1) * sizeof(b->item[0]));
        b->n--;
        return true;
    }
    return false;
}

int ancs_batch_settle(struct ancs_batch *b, struct ancs_batch_item *out, int *seen)
{
    int n = b->seen >= ANCS_BURST_MIN ? 0 : b->n;
    if (n) memcpy(out, b->item, (size_t)n * sizeof(b->item[0]));
    if (seen) *seen = b->seen;
    b->n = 0;
    b->seen = 0;
    return n;
}
