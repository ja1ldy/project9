/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "types.h"
#include "user.h"
#include "stat.h"
#include "mode.h"

extern int access(const char *, int);

static int
executable(const char *path)
{
  struct statx st;
  return statx(path, &st) == 0 && st.st.type == T_FILE && access(path, M_EXEC) == 0;
}

static int
which(const char *name, const char *path, int all)
{
  char candidate[2048];
  const char *start;
  uint len = strlen(name), n;
  int found = 0;
  if(!len) return 1;
  if(strchr(name, '/')){
    if(!executable(name)) return 1;
    printf(1, "%s\n", name);
    return 0;
  }
  do {
    start = path;
    while(*path && *path != ':') path++;
    n = path-start;
    if(n + len + 2 <= sizeof(candidate)){
      if(n){
        memmove(candidate, start, n);
        candidate[n++] = '/';
      }
      strcpy(candidate+n, name);
      if(executable(candidate)){
        printf(1, "%s\n", candidate);
        found = 1;
        if(!all) break;
      }
    }
  } while(*path && *path++ == ':');
  return !found;
}

int
main(int argc, char **argv)
{
  int all = 0, i = 1, rc = 0;
  const char *path = getenv("PATH");
  if(!path) path = "/bin:/usr/bin:/usr/X11/bin";
  if(i < argc && !strcmp(argv[i], "-a")){ all = 1; i++; }
  if(i < argc && !strcmp(argv[i], "--")) i++;
  if(i == argc){ printf(2, "usage: which [-a] command ...\n"); return 2; }
  for(; i < argc; i++) rc |= which(argv[i], path, all);
  return rc;
}
