/* SPDX-License-Identifier: ISC */
#include "p9.h"
/* count the union of enabled usable ranges excluding any enabled reserved range */
uint64_t memory_usable(const struct memory_range *map, size_t n) {
    uint64_t edges[P9_MAP_MAX*2];
    size_t m = 0;
    if (n > P9_MAP_MAX) n = P9_MAP_MAX;
    for (size_t i = 0; i < n; ++i) {
        if (!(map[i].attributes & 1) || !map[i].length || map[i].length > UINT64_MAX-map[i].base) continue;
        edges[m++] = map[i].base;
        edges[m++] = map[i].base + map[i].length;
    }
    for (size_t i = 1; i < m; ++i) {
        uint64_t v = edges[i]; size_t j = i;
        while (j && edges[j-1] > v) { edges[j] = edges[j-1]; --j; }
        edges[j] = v;
    }
    uint64_t total = 0;
    for (size_t i = 1; i < m; ++i) {
        uint64_t a = edges[i-1], b = edges[i];
        if (a == b) continue;
        int usable = 0, reserved = 0;
        for (size_t j = 0; j < n; ++j) {
            const struct memory_range *r = &map[j];
            if (!(r->attributes & 1) || !r->length || r->length > UINT64_MAX-r->base) continue;
            if (a >= r->base && b <= r->base+r->length) {
                if (r->type == 1) usable = 1; else reserved = 1;
            }
        }
        if (usable && !reserved) total += b-a;
    }
    return total;
}
