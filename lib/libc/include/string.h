/* SPDX-License-Identifier: ISC */
#ifndef P9_STRING_H
#define P9_STRING_H
#include <stddef.h>
void *memcpy(void *restrict,const void *restrict,size_t);
void *memmove(void *,const void *,size_t);
void *memset(void *,int,size_t);
int memcmp(const void *,const void *,size_t);
size_t strlen(const char *);
int strcmp(const char *,const char *);
int strncmp(const char *,const char *,size_t);
char *strcpy(char *restrict,const char *restrict);
char *strchr(const char *,int);
size_t strnlen(const char *,size_t);
char *strrchr(const char *,int);
char *strncpy(char *restrict,const char *restrict,size_t);
char *strcat(char *restrict,const char *restrict);
void *memchr(const void *,int,size_t);
char *strstr(const char *,const char *);
size_t strspn(const char *,const char *);
size_t strcspn(const char *,const char *);
char *strpbrk(const char *,const char *);
size_t strlcpy(char *,const char *,size_t);
size_t strlcat(char *,const char *,size_t);
char *strdup(const char *);
char *strndup(const char *,size_t);
char *strerror(int);
char *strtok(char *restrict,const char *restrict);
char *strsep(char **,const char *);
char *strtok_r(char *restrict,const char *restrict,char **restrict);
char *strncat(char *restrict,const char *restrict,size_t);
char *strsignal(int);
int strcasecmp(const char *,const char *);
int strncasecmp(const char *,const char *,size_t);
#endif
