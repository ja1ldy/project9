/* SPDX-License-Identifier: ISC */
#include "p9.h"
int vm_valid_mapping(uint64_t va,uint64_t pa,unsigned flags,uint64_t limit) {
    if(va<VM_BASE || va>=VM_END || (va&4095) || (pa&4095) || !pa || pa>=limit || limit-pa<PAGE_SIZE) return 0;
    if(flags&~(VM_WRITE|VM_EXEC|VM_MMIO)) return 0;
    if((flags&VM_EXEC) && (flags&(VM_WRITE|VM_MMIO))) return 0;
    return 1;
}
