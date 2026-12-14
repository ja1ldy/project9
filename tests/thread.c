/* SPDX-License-Identifier: ISC */
#include "p9.h"
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include <sys/mman.h>
void vm_guard(uintptr_t addr) {
    assert(!(addr&4095));assert(mprotect((void *)addr,4096,PROT_NONE)==0);
}
_Noreturn void halt(void) {abort();}
int main(void) {assert(thread_test());puts("thread: native amd64 context switch, guarded stacks, round-robin yield and exit PASS");}
