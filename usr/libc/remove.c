/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include <stdio.h>
#include <unistd.h>
#include <sys/stat.h>
int remove(const char *path)
{
  struct stat st;
  if (unlink(path) == 0) return 0;
  if (stat(path, &st) == 0 && S_ISDIR(st.st_mode)) return rmdir(path);
  return -1;
}
