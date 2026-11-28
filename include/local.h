/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#ifndef P9_LOCAL_H
#define P9_LOCAL_H
#define AF_UNIX 1
#define AF_LOCAL AF_UNIX
#define SOCK_STREAM 1
#define SOCK_DGRAM 2
#define IPPROTO_UDP 17
#define IPPROTO_ICMP 1
#define INADDR_ANY 0U
#define INADDR_BROADCAST 0xffffffffU
#define SOL_SOCKET 1
#define SO_BROADCAST 6
#define SO_KEEPALIVE 9
#define SO_ERROR 4
#define MSG_DONTWAIT 0x40
#define SOCK_NONBLOCK 0x800
#define SOCK_CLOEXEC 0x80000
#define SHUT_RD 0
#define SHUT_WR 1
#define SHUT_RDWR 2
#define AF_INET 2
#define PF_INET AF_INET
#define IPPROTO_IP 0
#define IPPROTO_TCP 6
#define INADDR_LOOPBACK 0x7f000001U
struct in_addr { unsigned int s_addr; };
struct sockaddr_in {
  unsigned short sin_family, sin_port;
  struct in_addr sin_addr;
  char sin_zero[8];
};
struct sockaddr_un {
  unsigned short sun_family;
  char sun_path[108];
};
#endif
