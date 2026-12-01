/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#ifndef P9_IP4KERN_H
#define P9_IP4KERN_H
#include "ip4.h"
#include "p9pf.h"
int pfconfigure(int,struct pf_status *);
struct udp;
struct file;
void ip4init(void);
void ip4tick(void);
int ip4configure(int,struct ip4config *);
int ip4ping(struct ip4echo *);
int ip4trace(struct ip4trace *);
int udpalloc(struct file *);
void udpclose(struct udp *);
int udpbind(struct udp *,unsigned int,unsigned int,int);
int udpconnect(struct udp *,unsigned int,unsigned int);
int udpbroadcast(struct udp *,int);
int udpsend(struct udp *,const char *,int,unsigned int,unsigned int,int,int);
int udprecv(struct udp *,char *,int,unsigned int *,unsigned int *,int);
int udpready(struct udp *,int);
struct tcp;
struct tcplistener;
int tcpbind(struct tcplistener **,unsigned int,unsigned int);
int tcplisten(struct tcplistener *,int);
void tcpunlisten(struct tcplistener *);
int tcpacceptready(struct tcplistener *);
int tcpaccept(struct tcplistener *,struct tcp **,int);
int tcpaddress(struct tcp *,int,unsigned int *,unsigned int *);
int tcpsoerror(struct tcp *);
void tcppeer(struct tcp *,unsigned int *,unsigned int *);
int tcpopen(struct tcp **,unsigned int,unsigned int,int);
void tcpclose(struct tcp *);
int tcpshutdown(struct tcp *,int);
int tcpio(struct tcp *,char *,int,int,int);
int tcpready(struct tcp *,int);
int tcpqueued(struct tcp *);
int tcpevents(struct tcp *);
#endif
