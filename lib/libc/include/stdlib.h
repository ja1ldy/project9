/* SPDX-License-Identifier: ISC */
#ifndef P9_STDLIB_H
#define P9_STDLIB_H
int putenv(char *);
#include <stddef.h>
int mbtowc(wchar_t *,const char *,size_t);
int wctomb(char *,wchar_t);
void *bsearch(const void *,const void *,size_t,size_t,int (*)(const void *,const void *));
void abort(void) __attribute__((noreturn));
static inline int abs(int x){return x<0?-x:x;}
#include <stddef.h>
void *malloc(size_t);
void free(void *);
void *calloc(size_t,size_t);
void *realloc(void *,size_t);
long strtol(const char *,char **,int);
unsigned long strtoul(const char *,char **,int);
long long strtoll(const char *,char **,int);
unsigned long long strtoull(const char *,char **,int);
int atoi(const char *);long atol(const char *);
void *reallocarray(void *,size_t,size_t);
char *getenv(const char *);
int setenv(const char *,const char *,int);
int unsetenv(const char *);
_Noreturn void exit(int);
#define EXIT_SUCCESS 0
#define EXIT_FAILURE 1
void qsort(void *,size_t,size_t,int (*)(const void *,const void *));
#define RAND_MAX 2147483647
int mkstemp(char *);
int rand(void);void srand(unsigned);
#endif
