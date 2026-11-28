#include <sys/types.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/param.h>
#include <errno.h>
#include <time.h>
#include <unistd.h>
#include <sys/stat.h>
#ifdef __project9__
#define O_EXLOCK 0
#define O_SHLOCK 0
#define EFTYPE EINVAL
#define _POSIX_VDISABLE 0
#define S_ISFIFO(m) (((m)&0170000)==0010000)
#define S_ISBLK(m) (((m)&0170000)==0060000)
#define ACCESSPERMS 0777
#define ALLPERMS 07777
#define _SC_HOST_NAME_MAX 1000
#define _POSIX_HOST_NAME_MAX 255
#endif
const char *getprogname(void);
void setprogname(const char *);
int asprintf(char **,const char *,...);
int mkstemp(char *);
int fsync(int);
#define vfork fork
char *strsignal(int);

int ftruncate(int, off_t);
