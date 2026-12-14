/* SPDX-License-Identifier: ISC */
#ifndef P9_INTTYPES_H
#define P9_INTTYPES_H
#include <stdint.h>
#define PRId64 "ld"
#define PRIi64 "li"
#define PRIu64 "lu"
#define PRIx64 "lx"
#define PRIX64 "lX"
#define PRIo64 "lo"
#define PRIdMAX "jd"
#define PRIiMAX "ji"
#define PRIuMAX "ju"
#define PRIxMAX "jx"
#define PRIXMAX "jX"
#define PRIoMAX "jo"
#define PRIdPTR "ld"
#define PRIuPTR "lu"
#define PRIxPTR "lx"
intmax_t strtoimax(const char *,char **,int);
uintmax_t strtoumax(const char *,char **,int);
#endif
