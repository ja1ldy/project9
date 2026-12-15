/* SPDX-License-Identifier: ISC */
#ifndef P9_WCHAR_H
#define P9_WCHAR_H
#include <stddef.h>
#include <stdint.h>
typedef uint32_t wint_t;
#define WEOF ((wint_t)-1)
size_t wcslen(const wchar_t *);
wchar_t *wcscpy(wchar_t *,const wchar_t *);
wchar_t *wcsncpy(wchar_t *,const wchar_t *,size_t);
#endif
