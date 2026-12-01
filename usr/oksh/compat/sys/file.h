#ifndef PKSH_SYS_FILE_H
#define PKSH_SYS_FILE_H
#define LOCK_EX 2
#define LOCK_NB 4
#define LOCK_UN 8
int flock(int, int);
#endif
