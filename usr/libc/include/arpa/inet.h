/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#ifndef P9_LIBC_ARPA_INET_H
#define P9_LIBC_ARPA_INET_H
#include <netinet/in.h>
#include <sys/socket.h>
#define INET_ADDRSTRLEN 16
int inet_pton(int,const char *,void *);
const char *inet_ntop(int,const void *,char *,socklen_t);
int inet_aton(const char *,struct in_addr *);
uint32_t inet_addr(const char *);
char *inet_ntoa(struct in_addr);
#endif
