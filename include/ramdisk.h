/* SPDX-License-Identifier: ISC */
#ifndef P9_RAMDISK_H
#define P9_RAMDISK_H
#include <stdint.h>
#define P9_RD_BASE UINT64_C(0x400000)
#define P9_RD_BYTES UINT64_C(0x3000000)
#define P9_RD_ROOT_OFFSET UINT64_C(0x1000000)
#define P9_RD_SECTORS (P9_RD_BYTES/512)
#define P9_RD_MODE 2u
#define P9_INSTALL_QUERY 0u
#define P9_INSTALL_BEGIN 1u
#define P9_INSTALL_STEP 2u
#define P9_INSTALL_CONFIRM 0x50394921u
long install_control(unsigned, unsigned, unsigned);
#endif
