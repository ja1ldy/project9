/* SPDX-License-Identifier: ISC */
#ifndef P9_SOCKET_H
#define P9_SOCKET_H
#include <p9libc.h>
#define AF_UNIX 1
#define AF_LOCAL AF_UNIX
#define PF_UNIX AF_UNIX
#define SOCK_STREAM 1
typedef unsigned short sa_family_t;
typedef unsigned int socklen_t;
struct sockaddr {sa_family_t sa_family;char sa_data[14];};
int socket(int,int,int);
int socketpair(int,int,int,int [2]);
int bind(int,const struct sockaddr *,socklen_t);
int connect(int,const struct sockaddr *,socklen_t);
int listen(int,int);
int accept(int,struct sockaddr *,socklen_t *);
#endif
