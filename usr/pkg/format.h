/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#ifndef P9_PKG_FORMAT_H
#define P9_PKG_FORMAT_H

#include <stddef.h>
#include <signal.h>
extern volatile sig_atomic_t pkgcancelled;
#define PKG_TEXT_MAX (1024U*1024)
#define PKG_ARCHIVE_MAX (64U*1024*1024)
#define PKG_EXPANDED_MAX (128U*1024*1024)
#define PKG_COUNT_MAX 4096

struct package {
  char *name, *version, *digest, *deps;
  unsigned long bytes;
};

struct repository {
  unsigned long generation;
  char indexdigest[65], keydigest[65];
};

int pkgname(const char *);
int pkgversion(const char *);
int pkgpath(const char *);
int pkgdigest(const char *);
int pkgdecimal(const char *, unsigned long, unsigned long *);
int pkgopen(const char *, unsigned long);
int pkgread(int, void *, size_t);
int pkgfields(char *, char **, int);
char *pkgline(char **);
int pkgindex(const char *, const char *, const char *, const char *, const char *, struct package *, struct repository *);
int pkgstate(const char *, const struct repository *, int);
int pkgstatefinish(void);
int pkgarchive(const char *, const struct package *, int);
int pkgwrite(int, const void *, size_t);
int pkgstagebegin(const struct package *);
int pkgstagerecord(const char *, size_t);
int pkgstagefile(int, unsigned long);
int pkgstageclose(int);
int pkgstagefinish(int);
int pkgpublish(const struct package *, char **, const unsigned char *, int);
int pkginfo(const char *, int);
int pkgoperate(const char *, int);
#endif
