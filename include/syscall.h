/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

// system call numbers
#define SYS_fork    1
#define SYS_exit    2
#define SYS_wait    3
#define SYS_pipe    4
#define SYS_read    5
#define SYS_kill    6
#define SYS_exec    7
#define SYS_fstat   8
#define SYS_chdir   9
#define SYS_dup    10
#define SYS_getpid 11
#define SYS_sbrk   12
#define SYS_sleep  13
#define SYS_uptime 14
#define SYS_open   15
#define SYS_write  16
#define SYS_mknod  17
#define SYS_unlink 18
#define SYS_link   19
#define SYS_mkdir  20
#define SYS_close  21
#define SYS_cps    22
#define SYS_freemem 23
#define SYS_setecho 24
#define SYS_setuid 25
#define SYS_getuid 26
#define SYS_forkjob 27
#define SYS_jobctl 28
#define SYS_sigaction 29
#define SYS_sigreturn 30
#define SYS_lseek 31
#define SYS_account 32
#define SYS_getcwd 33
#define SYS_unlinkdir 34
#define SYS_accountinfo 35
#define SYS_statx 36
#define SYS_fstatx 37
#define SYS_chmod 38
#define SYS_chown 39
#define SYS_getgid 40
#define SYS_setgid 41
#define SYS_umask 42
#define SYS_accountgid 43
#define SYS_getppid 44
#define SYS_waitpid 45
#define SYS_exitstatus 46
#define SYS_send_signal 47
#define SYS_execve 48
#define SYS_dup2 49
#define SYS_jobctlx 50
#define SYS_ttyctl 51
#define SYS_ioctl 52
#define SYS_getprocs 53
#define SYS_memlimit 54
#define SYS_fcntl 55
#define SYS_select 56
#define SYS_mmap 57
#define SYS_munmap 58
#define SYS_gettimeofday 59
#define SYS_fchmod 60
#define SYS_access 61
#define SYS_setsid 62
#define SYS_sigmask 63
#define SYS_sigactionx 64
#define SYS_rename 65
#define SYS_symlink 66
#define SYS_readlink 67
#define SYS_getdent 68
#define SYS_reboot 69
#define SYS_diskctl 70
#define SYS_installmount 71
#define SYS_sync 72
#define SYS_cpuquery 73
#define SYS_usbquery 74
#define SYS_disksync SYS_sync
#define SYS_socket 75
#define SYS_bind 76
#define SYS_listen 77
#define SYS_connect 78
#define SYS_accept 79
#define SYS_openpty 80
#define SYS_poll 81
#define SYS_shutdown 82
#define SYS_filemtime 83
#define SYS_statvfs 84
#define SYS_fstatvfs 85
#define SYS_pwlookup 86
#define SYS_pgroup 87
#define SYS_sigstate 88
#define SYS_sendto 89
#define SYS_recvfrom 90
#define SYS_setsockopt 91
#define SYS_ip4config 92
#define SYS_ip4echo 93

#define SYS_ip4trace 94

#define SYS_clock_gettime 95

#define SYS_rlimit 96

#define SYS_randomctl 97

#define SYS_lstatx 98

#define SYS_getsockname 99
#define SYS_getpeername 100
#define SYS_getsockopt 101
#define SYS_pread 102
#define SYS_pwrite 103

#define SYS_fstatx2 104
#define SYS_filelock 105
#define SYS_statx2 106
#define SYS_lstatx2 107
#define SYS_filetruncate 108
#define SYS_getprocargv 109

#define SYS_getgroups 110
#define SYS_setgroups 111
#define SYS_accountgroups 112
#define SYS_doas 113

#define SYS_sigsuspend 114
#define SYS_alarm 115
#define SYS_rusage 116

#define SYS_geteuid 117
#define SYS_getegid 118
#define SYS_getresuid 119
#define SYS_getresgid 120
#define SYS_setresuid 121
#define SYS_setresgid 122
#define SYS_getruid 123
#define SYS_getrgid 124
#define SYS_setid 125
#define SYS_pledge 126
#define SYS_unveil 127
#define SYS_sigaction2 128

#define SYS_klogread 129

#define SYS_pfctl 130
