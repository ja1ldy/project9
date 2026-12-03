/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#ifndef P9_NETDEV_H
#define P9_NETDEV_H
#define NET_MAX_FRAME 1514
#define NET_MIN_FRAME 14
#define NETIOINFO 0x6e01
struct netinfo {
  unsigned char mac[6];
  unsigned short device;
  unsigned int link, rx, tx, drops;
};
#ifndef P9_KERNEL_IP4
int p9_netinfo(int, struct netinfo *);
#endif
struct pci_device;
void refound(const struct pci_device *);
int reonline(void);
int reinfo(struct netinfo *);
int reready(int);
int rerecv(char *,int);
int resend(const char *,int);
int netselected(void);
void netregister(void);
int netminorinfo(int,struct netinfo *);
void emfound(const struct pci_device *);
int eminfo(struct netinfo *);
int emrecv(char *, int);
int emsend(const char *, int);
int ip4active(void);
int ip4rawrecv(char *,int);
int ip4rawsend(const char *,int);
#endif
