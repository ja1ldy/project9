/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#ifndef P9_PF_H
#define P9_PF_H

#define PF_VERSION 1
#define PF_MAX_RULES 32
#define PF_GET 0
#define PF_SET 1
#define PF_IN 1
#define PF_OUT 2
#define PF_BLOCK 0
#define PF_PASS 1
#define PF_ANY 0
#define PF_ICMP 1
#define PF_TCP 6
#define PF_UDP 17

struct pf_rule {
  unsigned int direction, action, protocol, port;
};

struct pf_config {
  unsigned int version, enabled, count;
  struct pf_rule rules[PF_MAX_RULES];
};

struct pf_status {
  struct pf_config config;
  unsigned int passed, blocked, full, udp_states;
};

#endif
