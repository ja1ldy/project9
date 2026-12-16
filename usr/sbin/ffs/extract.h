/* SPDX-License-Identifier: ISC */
#ifndef P9_EXTRACT_H
#define P9_EXTRACT_H
#include <stdint.h>
#include <stddef.h>
int stream_image(const char *,uint64_t,int (*)(void *,uint64_t,const uint8_t *,size_t),void *);
int extract_set(const char *,const char *);
int extract_install_set(const char *,const char *);
#endif
