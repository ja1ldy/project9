/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "types.h"
#include "user.h"
#include "klog.h"
#include "p9abi.h"

static char buffer[KLOG_SIZE];

int
main(int argc, char **argv)
{
  int n, off = 0, written;
  (void)argv;

  if(argc != 1){
    printf(2, "usage: dmesg\n");
    return 2;
  }
  n = klogread(buffer, sizeof(buffer));
  if(n < 0){
    printf(2, "dmesg: %s\n", n == -P9_EPERM ? "root permission required" : "cannot read kernel log");
    return 1;
  }
  while(off < n){
    written = write(1, buffer+off, n-off);
    if(written <= 0) return 1;
    off += written;
  }
  return 0;
}
