/* The identification change on the PC, with address checks on. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../ident.h"
#include "build/msgs.h"

static u32 find(const u8 *m, u32 len, u32 id, u32 *plen) {
    for (u32 p = 6; p < len; p += be16(m + p))
        if (be16(m + p + 2) == id) return *plen = be16(m + p), p;
    return 0;
}

int main(void) {
    u8 out[4096];
    u32 pl, p, n = add_route_guidance(car_ident, sizeof car_ident, out, sizeof out);
    assert(n == sizeof car_ident + sizeof rg_component + 10 && be16(out + 2) == n);
    p = find(out, n, 6, &pl), assert(p && pl == 4 + 34 && be16(out + p + pl - 4) == 0x5200 && be16(out + p + pl - 2) == 0x5203);
    p = find(out, n, 7, &pl), assert(p && pl == 4 + 28 && be16(out + p + pl - 2) == 0x5204);
    p = find(out, n, 30, &pl), assert(p && pl == sizeof rg_component);
    assert(be16(out + p + pl + 2) == 34); /* in number order, before the plan ID */
    { u32 q = 4; while (q < pl) q += be16(out + p + q); assert(q == pl); } /* inner lengths add up */
    { u32 q = 6; while (q < sizeof rg_start) q += be16(rg_start + q); assert(q == sizeof rg_start && be16(rg_start + 2) == q); }
    assert(!add_route_guidance(own_ident, sizeof own_ident, out, sizeof out)); /* car asks itself */
    assert(!add_route_guidance(car_ident, sizeof car_ident, out, sizeof car_ident + 20)); /* no room */
    for (u32 c = 0; c < sizeof car_ident; c++) { /* cut-off messages, exact buffers */
        u8 *m = malloc(c + 1);
        memcpy(m, car_ident, c);
        if (c > 3) put16(m + 2, c);
        add_route_guidance(m, c, out, sizeof out);
        free(m);
    }
    srand(1);
    for (int i = 0; i < 300000; i++) { /* damaged messages */
        u8 *m = malloc(sizeof car_ident), *o = malloc(700);
        memcpy(m, car_ident, sizeof car_ident);
        for (int k = 0; k < 3; k++) m[6 + rand() % (sizeof car_ident - 6)] = rand();
        assert(add_route_guidance(m, sizeof car_ident, o, 700) <= 700);
        free(m), free(o);
    }
    puts("pc test passed");
    return 0;
}
