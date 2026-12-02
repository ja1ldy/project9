/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#ifndef PROJECT9_PROCINFO_H
#define PROJECT9_PROCINFO_H

struct procinfo {
  int pid, ppid, pgid, uid, gid;
  unsigned int size; /* virtual size or zero when hidden */
  char state;
  char name[16];
};

#define PROCARGV_MAX 4096

int getprocs(struct procinfo *, int);
int getprocargv(int, char *, int);

#endif
