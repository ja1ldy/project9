/* SPDX-License-Identifier: ISC */
#ifndef P9_LIBC_H
#define P9_LIBC_H
#define EILSEQ 84
#define E2BIG 7
#include <stddef.h>
#include <stdint.h>
typedef int pid_t;
typedef uint32_t uid_t,gid_t,mode_t,ino_t;
typedef long ssize_t;
typedef long off_t;
extern int errno;
#define ENOENT 2
#define EFAULT 14
#define ENOTDIR 20
#define EISDIR 21
#define ERANGE 34
#define EINTR 4
#define EAGAIN 11
#define EWOULDBLOCK EAGAIN
#define EPIPE 32
#define EADDRINUSE 98
#define ECONNREFUSED 111
#define EPERM 1
#define ESRCH 3
#define ENOTTY 25
#define EIO 5
#define ENODEV 19
#define ENOMEM 12
#define EACCES 13
#define EINVAL 22
#define ENOSPC 28
#define EROFS 30
#define EBADF 9
#define ECHILD 10
#define ENOEXEC 8
struct p9_stat_time {long tv_sec,tv_nsec;};
struct stat {uint64_t st_size;uint32_t st_mode,st_ino,st_uid,st_gid,st_nlink,st_dev;uint64_t st_blocks;struct p9_stat_time st_atim,st_mtim,st_ctim;};
#define st_atime st_atim.tv_sec
#define st_mtime st_mtim.tv_sec
#define st_ctime st_ctim.tv_sec
#define ENOSYS 38
#define ENOTSUP 95
#define EEXIST 17
#define EMFILE 24
#define ESPIPE 29
#define EOVERFLOW 75
#define ENAMETOOLONG 36
int lstat(const char *,struct stat *);
int symlink(const char *,const char *);
ssize_t readlink(const char *,char *,size_t);
#define O_ACCMODE 3
#define O_RDONLY 0
#define O_WRONLY 1
#define O_RDWR 2
#define O_APPEND 8
#define O_CREAT 16
#define O_TRUNC 32
#define O_EXCL 64
#define O_NONBLOCK 128
#define F_DUPFD 0
#define F_GETFD 1
#define F_SETFD 2
#define F_DUPFD_CLOEXEC 5
#define FD_CLOEXEC 1
#define F_GETFL 3
#define F_SETFL 4
int fcntl(int,int,...);
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2
#define WNOHANG 1
#define WIFEXITED(s) (((s)&255)==0)
#define WEXITSTATUS(s) (((s)>>8)&255)
#define WUNTRACED 2
#define WCONTINUED 4
#define WIFSTOPPED(s) (((s)&255)==127)
#define WSTOPSIG(s) (((s)>>8)&255)
#define WIFCONTINUED(s) ((s)==0xffff)
#define WIFSIGNALED(s) (((s)&127)!=0 && !WIFSTOPPED(s) && !WIFCONTINUED(s))
#define WTERMSIG(s) ((s)&127)
#define WCOREDUMP(s) (0)
#define SIGKILL 9
#define SIGTERM 15
pid_t fork(void);
int execve(const char *,char *const [],char *const []);
pid_t waitpid(pid_t,int *,int);
pid_t getpid(void);
pid_t getppid(void);
pid_t getpgrp(void);
pid_t getpgid(pid_t);
int setpgid(pid_t,pid_t);
pid_t getsid(pid_t);
pid_t setsid(void);
_Noreturn void _exit(int);
int pipe(int [2]);
int kill(pid_t,int);
int sched_yield(void);
ssize_t read(int,void *,size_t);
ssize_t write(int,const void *,size_t);
int open(const char *,int,...);
int close(int);
int fstat(int,struct stat *);
int stat(const char *,struct stat *);
int ftruncate(int,off_t);
int chmod(const char *,unsigned);
int fchmod(int,mode_t);
int rename(const char *,const char *);
int unlink(const char *);
int mkdir(const char *,unsigned);
int rmdir(const char *);
int dup(int);
int dup2(int,int);
off_t lseek(int,off_t,int);
int chdir(const char *);
char *getcwd(char *,size_t);
int isatty(int);
int getpagesize(void);
pid_t tcgetpgrp(int);
int tcsetpgrp(int,pid_t);
int brk(void *);
void *sbrk(intptr_t);
void sync(void);
int fsync(int);
#endif
