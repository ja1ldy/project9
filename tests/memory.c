/* SPDX-License-Identifier: ISC */
#include "p9.h"
#include <assert.h>
#include <stdio.h>
int main(void) {
    struct memory_range m[] = {
        {0, 100, 1, 1}, {50, 150, 1, 1}, {80, 40, 2, 1},
        {1000, 10, 1, 0}, {UINT64_MAX-1, 10, 1, 1},
        {UINT64_C(0x100000000), 4096, 1, 1}
    };
    assert(memory_usable(m, 6) == 160+4096);
    assert(memory_usable(m, 0) == 0);
    puts("memory: overlap, reservation, disabled range, overflow and >4GiB PASS");
    return 0;
}
