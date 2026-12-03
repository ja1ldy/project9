/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#ifndef P9_IP4_H
#define P9_IP4_H
#define IP4_GET 0
#define IP4_SET 1
#define IP4_GET_EM 2
#define IP4_GET_RE 3
#define IP4_MAX_UDP 1472
#define IP4_BROADCAST 0xffffffffU
#define IP4_ACTIVE 1
struct ip4config {
  unsigned int flags, address, mask, gateway, dns, lease;
};
struct ip4echo {
  unsigned int address, sequence, milliseconds, ttl;
};
struct ip4trace {
  unsigned int address, sequence, hops, responder, milliseconds, type, code;
};
#ifndef P9_KERNEL_IP4
int p9_ip4config(int,struct ip4config *);
int p9_ip4echo(struct ip4echo *);
int p9_ip4trace(struct ip4trace *);
#endif
#endif
