/* SPDX-License-Identifier: ISC */
#ifndef P9_UNISTD_H
#define P9_UNISTD_H
int usleep(unsigned);int execvp(const char *,char *const []);int execl(const char *,const char *,...);int getdtablesize(void);
#include <p9libc.h>
extern char **environ;
uid_t getuid(void);uid_t geteuid(void);gid_t getgid(void);gid_t getegid(void);
int setuid(uid_t);int seteuid(uid_t);int setgid(gid_t);int setegid(gid_t);
int setreuid(uid_t,uid_t);int setregid(gid_t,gid_t);int setresuid(uid_t,uid_t,uid_t);int setresgid(gid_t,gid_t,gid_t);
int getentropy(void *,size_t);
int getgroups(int,gid_t *);int gethostname(char *,size_t);
long sysconf(int);
#define _SC_PAGESIZE 1
#define _SC_PAGE_SIZE _SC_PAGESIZE
#define _SC_OPEN_MAX 2
#define _SC_CLK_TCK 3
#define _SC_CHILD_MAX 4
extern char *optarg;extern int optind,opterr,optopt,optreset;
int getopt(int,char *const [],const char *);
#define STDIN_FILENO 0
#define STDOUT_FILENO 1
#define STDERR_FILENO 2
#define _POSIX_VDISABLE 0
#define _CS_PATH 1
size_t confstr(int,char *,size_t);
char *getlogin(void);char *ttyname(int);
unsigned sleep(unsigned);int nice(int);
#define F_OK 0
#define X_OK 1
#define W_OK 2
#define R_OK 4
int access(const char *,int);
unsigned alarm(unsigned);
#endif
