/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#ifndef P9_NETDB_H
#define P9_NETDB_H
#include <sys/socket.h>
struct hostent { char *h_name, **h_aliases; int h_addrtype,h_length; char **h_addr_list; };
#define h_addr h_addr_list[0]
extern int h_errno;
#define HOST_NOT_FOUND 1
#define TRY_AGAIN 2
#define NO_RECOVERY 3
#define NO_DATA 4
struct hostent *gethostbyname(const char *);
struct addrinfo {
  int ai_flags,ai_family,ai_socktype,ai_protocol;
  socklen_t ai_addrlen;
  struct sockaddr *ai_addr;
  char *ai_canonname;
  struct addrinfo *ai_next;
};
#define AI_PASSIVE 1
#define AI_CANONNAME 2
#define AI_NUMERICHOST 4
#define AI_NUMERICSERV 8
#define AF_UNSPEC 0
#define EAI_BADFLAGS -1
#define EAI_NONAME -2
#define EAI_AGAIN -3
#define EAI_FAIL -4
#define EAI_FAMILY -6
#define EAI_SOCKTYPE -7
#define EAI_SERVICE -8
#define EAI_MEMORY -10
int getaddrinfo(const char *,const char *,const struct addrinfo *,struct addrinfo **);
void freeaddrinfo(struct addrinfo *);
const char *gai_strerror(int);
#endif
