/* SPDX-License-Identifier: ISC */
#ifndef P9_POLL_H
#define P9_POLL_H
#include <p9libc.h>
typedef unsigned long nfds_t;
struct pollfd {int fd;short events,revents;};
#define POLLIN 1
#define POLLOUT 4
#define POLLERR 8
#define POLLHUP 16
#define POLLNVAL 32
int poll(struct pollfd *,nfds_t,int);
#endif
