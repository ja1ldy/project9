/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include <stdlib.h>
#include <stdint.h>
#include <ctype.h>
#include <math.h>
#include <errno.h>
#include <limits.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <unistd.h>
#include "../../include/version.h"

long atol(const char *s) { return strtol(s, 0, 10); }
float strtof(const char *s, char **end) { return (float)strtod(s, end); }
float ceilf(float x) { return (float)ceil(x); }
float floorf(float x) { return (float)floor(x); }
int isascii(int c) { return (unsigned)c < 128; }
static uint32_t randstate = 1;
void srand(unsigned seed) { randstate = seed; }
int rand(void) { randstate = randstate * 1103515245U + 12345U; return (int)(randstate >> 1); }
int uname(struct utsname *u) {
 if (!u) { errno = EFAULT; return -1; }
 memset(u, 0, sizeof(*u));
 strcpy(u->sysname, PROJECT9_SYSNAME); strcpy(u->release, PROJECT9_VERSION);
 strcpy(u->version, PROJECT9_RELEASE); strcpy(u->machine, PROJECT9_MACHINE);
 return gethostname(u->nodename, sizeof(u->nodename));
}
/* resolve path components and symlinks without changing the working directory */
char *realpath(const char *path, char *out) {
 char pending[PATH_MAX], resolved[PATH_MAX], target[PATH_MAX], next[PATH_MAX];
 unsigned links = 0;
 struct stat st;
 if (!path || !*path) { errno = ENOENT; return 0; }
 if (strlcpy(pending, path, sizeof(pending)) >= sizeof(pending)) goto longpath;
 if (*path == '/') strcpy(resolved, "/");
 else if (!getcwd(resolved, sizeof(resolved))) return 0;
 while (*pending) {
  char *s = pending, *e; size_t n, base;
  while (*s == '/') s++;
  if (!*s) break;
  e = strchr(s, '/'); if (!e) e = s + strlen(s);
  n = e - s;
  if (n == 1 && *s == '.') { memmove(pending,e,strlen(e)+1); continue; }
  if (n == 2 && s[0] == '.' && s[1] == '.') {
   char *slash = strrchr(resolved, '/'); if (slash == resolved) slash[1] = 0; else *slash = 0;
   memmove(pending,e,strlen(e)+1); continue;
  }
  base = strlen(resolved);
  if (base + n + 1 >= sizeof(resolved)) goto longpath;
  if (base > 1) strcat(resolved,"/");
  strncat(resolved,s,n);
  if (lstat(resolved,&st) < 0) return 0;
  if (S_ISLNK(st.st_mode)) {
   ssize_t len;
   if (++links > 40) { errno = ELOOP; return 0; }
   len = readlink(resolved,target,sizeof(target)-1);
   if (len < 0) return 0;
   if (len >= sizeof(target)-1) goto longpath;
   target[len] = 0;
   if (strlcpy(next,target,sizeof(next)) >= sizeof(next) || strlcat(next,e,sizeof(next)) >= sizeof(next)) goto longpath;
   strcpy(pending,next); resolved[base] = 0;
   if (*target == '/') strcpy(resolved,"/");
   continue;
  }
  if (*e && !S_ISDIR(st.st_mode)) { errno = ENOTDIR; return 0; }
  memmove(pending,e,strlen(e)+1);
 }
 if (!out) return strdup(resolved);
 strcpy(out,resolved); return out;
longpath: errno = ENAMETOOLONG; return 0;
}
