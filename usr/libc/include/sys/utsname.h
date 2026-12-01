/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#ifndef P9_UTSNAME_H
#define P9_UTSNAME_H
struct utsname { char sysname[65], nodename[65], release[65], version[65], machine[65]; };
int uname(struct utsname *);
#endif
