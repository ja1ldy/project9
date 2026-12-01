/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include <sys/stat.h>
#include <unistd.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include "p9records.h"
#include "diskctl.h"
static const char *mapped(const char *p) {
  static char path[4096];
  if (strcmp(p,"/mnt") && strncmp(p,"/mnt/",5)) return p;
  if (snprintf(path,sizeof(path),"%s%s",getenv("P9_TEST_MOUNT"),p+4)>=(int)sizeof(path)) abort();
  return path;
}
int p9_test_stat(const char *p, struct p9_stat_record *out) {
  struct stat st;
  if(stat(mapped(p),&st)<0) return -1;
  out->type=S_ISDIR(st.st_mode)?P9_T_DIR:P9_T_FILE;
  out->dev=DC_VOLUME;
  return 0;
}
int p9_test_readlink(const char *p,char *s,int n){return readlink(mapped(p),s,n);}
int p9_test_mkdir(const char *p){return mkdir(mapped(p),0755);}
int p9_test_chmod(const char *p,int m){return chmod(mapped(p),m);}
int p9_test_symlink(const char *t,const char *p){return symlink(t,mapped(p));}
int p9_test_open(const char *p,int f){return open(mapped(p),f==0?O_RDONLY:O_WRONLY|O_CREAT|O_EXCL,0644);}
void p9_test_printf(int fd,const char *fmt,...){va_list ap;va_start(ap,fmt);vdprintf(fd,fmt,ap);va_end(ap);}
int p9_test_write(int fd,const void *p,int n){return write(fd,p,n>8192?8192:n);}
