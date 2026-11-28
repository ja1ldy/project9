/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#ifndef P9_LIBC_STRINGS_H
#define P9_LIBC_STRINGS_H
#include <stddef.h>
int strcasecmp(const char *, const char *);
int strncasecmp(const char *, const char *, size_t);
int ffs(int);
#endif
