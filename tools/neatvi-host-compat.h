#ifndef P9_NEATVI_HOST_COMPAT_H
#define P9_NEATVI_HOST_COMPAT_H
#include <sys/stat.h>
#include <time.h>

static inline int
filemtime(const char *path, time_t *stamp)
{
  struct stat st;
  if(stat(path, &st) < 0)
    return -1;
  *stamp = st.st_mtime;
  return 0;
}
#endif
