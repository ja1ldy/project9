/* SPDX-License-Identifier: ISC */
#ifndef P9_SYSCALL_H
#define P9_SYSCALL_H
#include <stdint.h>
#define P9_SYS_EXIT 0
#define P9_SYS_GETPID 1
#define P9_SYS_WRITE 2
#define P9_SYS_READ 3
#define P9_SYS_UPTIME 4
#define P9_SYS_MEMINFO 5
#define P9_SYS_ISATTY 6
#define P9_SYS_BOOTMODE 7
#define P9_SYS_OPEN 8
#define P9_SYS_CLOSE 9
#define P9_SYS_LSEEK 10
#define P9_SYS_READDIR 11
#define P9_SYS_FSTAT 12
#define P9_SYS_RUN 13
#define P9_SYS_CHDIR 14
#define P9_SYS_GETCWD 15
#define P9_SYS_DUP 16
#define P9_SYS_DUP2 17
#define P9_SYS_FORK 18
#define P9_SYS_EXECVE 19
#define P9_SYS_WAITPID 20
#define P9_SYS_GETPPID 21
#define P9_SYS_YIELD 22
#define P9_SYS_PS 23
#define P9_SYS_KILL 24
#define P9_SYS_PIPE 25
#define P9_SYS_POWER 26
#define P9_SYS_SYNC 27
#define P9_SYS_FSYNC 28
#define P9_SYS_FSINFO 29
#define P9_SYS_CHMOD 30
#define P9_SYS_RENAME 31
#define P9_SYS_FTRUNCATE 32
#define P9_SYS_UNLINK 33
#define P9_SYS_MKDIR 34
#define P9_SYS_RMDIR 35
#define P9_SYS_ALLOC_ENABLED 36
#define P9_SYS_FB_INFO 37
#define P9_SYS_FB_CLAIM 38
#define P9_SYS_FB_SPAN 39
#define P9_SYS_INPUT 40
#define P9_SYS_MAP 41
#define P9_SYS_UNMAP 42
#define P9_SYS_STAT 43
#define P9_SYS_SOCKET 44
#define P9_SYS_BIND 45
#define P9_SYS_LISTEN 46
#define P9_SYS_CONNECT 47
#define P9_SYS_ACCEPT 48
#define P9_SYS_SOCKETPAIR 49
#define P9_SYS_POLL 50
#define P9_SYS_FCNTL 51
#define P9_SYS_MPROTECT 52
#define P9_SYS_BRK 53
#define P9_SYS_OPENPTY 54
#define P9_SYS_TTYCTL 55
#define P9_SYS_GETPGID 56
#define P9_SYS_SETPGID 57
#define P9_SYS_GETSID 58
#define P9_SYS_SETSID 59
#define P9_SYS_SIGACTION 60
#define P9_SYS_SIGMASK 61
#define P9_SYS_SIGRETURN 62
#define P9_SYS_SIGPENDING 63
#define P9_SYS_SIGSUSPEND 64
#define P9_SYS_SIGJUMP 65
#define P9_SYS_ALARM 66
#define P9_SYS_ACCESS 67
#define P9_SYS_READLINK 68
#define P9_SYS_REALTIME 69
#define P9_SYS_RUSAGE 70
#define P9_SYS_ENTROPY 71
#define P9_SYS_FLOCK 72
#define P9_SYS_UMASK 73
#define P9_SYS_TTYNAME 74
#define P9_SYS_FIONREAD 75
#define P9_SYS_FB_RECT 76
#define P9_SYS_INSTALL 77
#define P9_SYS_DISKINFO 78
#define P9_SYS_MOUNT 79
#define P9_SYS_UMOUNT 80
#define P9_SYS_SYMLINK 81
#define P9_SYS_DMESG 82
#define P9_SYS_FCHMOD 83
struct p9_diskinfo {uint64_t sectors,first;uint32_t sector_size,writable,mounted,reserved;};
#define P9_F_DUPFD 0
#define P9_F_GETFD 1
#define P9_F_SETFD 2
#define P9_F_GETFL 3
#define P9_F_SETFL 4
#define P9_F_DUPFD_CLOEXEC 5
#define P9_FD_CLOEXEC 1
#define P9_O_NONBLOCK 128
#define P9_O_APPEND 8
#define P9_POLLIN 1
#define P9_POLLOUT 4
#define P9_POLLERR 8
#define P9_POLLHUP 16
#define P9_POLLNVAL 32
struct p9_pollfd {int32_t fd;int16_t events,revents;};
#define P9_O_CREAT 16
#define P9_O_TRUNC 32
#define P9_O_EXCL 64
struct p9_fsinfo {uint64_t free_blocks,free_frags,free_inodes,first_block;uint32_t first_inode,format;};
#define P9_WNOHANG 1
#define P9_WUNTRACED 2
#define P9_WCONTINUED 4
#define P9_PROC_MAX 64
struct p9_procinfo {uint32_t pid,ppid,state;};
struct p9_stat {uint64_t size;uint32_t mode,ino,uid,gid,nlink,dev;uint64_t blocks;int64_t atime,ansec,mtime,mnsec,ctime,cnsec;};
struct p9_dirent {uint32_t ino;char name[256];};
struct p9_meminfo { uint64_t total, available; };
#endif
