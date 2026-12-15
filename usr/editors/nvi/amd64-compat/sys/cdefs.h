/* SPDX-License-Identifier: ISC */
#ifndef P9_CDEFS_H
#define P9_CDEFS_H
#define __BEGIN_DECLS
#define __END_DECLS
#define __P(x) x
#define __RCSID(x)
#define __COPYRIGHT(x)
#define __dead __attribute__((__noreturn__))
#define __unused __attribute__((__unused__))
#define __UNCONST(x) ((void *)(uintptr_t)(const void *)(x))
#define __predict_false(x) __builtin_expect(!!(x),0)
#define __predict_true(x) __builtin_expect(!!(x),1)
#endif
