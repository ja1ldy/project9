/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include <netdb.h>
#include <arpa/inet.h>
#include <errno.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include <project9/ip4.h>
#include <project9/dnswire.h>

int p9_ip4config(int,struct ip4config *);
extern int uptime(void);
int h_errno;
static unsigned int serial;
static unsigned int nameserver(void)
{
  struct ip4config cfg;
  if(p9_ip4config(IP4_GET,&cfg)==0 && cfg.dns) return cfg.dns;
  FILE *f=fopen("/etc/resolv.conf","r");
  if(!f) return 0;
  char line[128],word[16],addr[16]; unsigned int ip=0;
  while(fgets(line,sizeof line,f)){
    if(sscanf(line,"%15s %15s",word,addr)==2 && !strcmp(word,"nameserver") && ip4parse(addr,&ip)==0 && ip4unicast(ip)) break;
    ip=0;
  }
  fclose(f);return ip;
}
static int hostslookup(const char *name,unsigned int *ips,char *canonical)
{
  FILE *f=fopen("/etc/hosts","r");if(!f)return 0;
  char line[512];int count=0;
  while(fgets(line,sizeof line,f)){
    if(!strchr(line,'\n') && !feof(f)){int ch;while((ch=fgetc(f))!=EOF && ch!='\n');continue;}
    char *comment=strchr(line,'#');if(comment)*comment=0;
    char *save=0,*ip=strtok_r(line," \t\r\n",&save),*first=strtok_r(0," \t\r\n",&save);
    unsigned int address;if(!ip || !first || strlen(first)>DNS_MAX_NAME || ip4parse(ip,&address)<0)continue;
    int match=dnssame(first,name);char *alias;
    while(!match && (alias=strtok_r(0," \t\r\n",&save)))match=dnssame(alias,name);
    if(!match)continue;
    int duplicate=0;for(int i=0;i<count;i++)if(ips[i]==address)duplicate=1;
    if(!duplicate){if(!count)strcpy(canonical,first);ips[count++]=address;if(count==DNS_MAX_ADDR)break;}
  }
  fclose(f);return count;
}
static int lookup(const char *name,unsigned int *ips,char *canonical)
{
  unsigned int numeric,ns;
  if(!name || !*name || strlen(name)>DNS_MAX_NAME+1){h_errno=HOST_NOT_FOUND;return -1;}
  if(ip4parse(name,&numeric)==0){ ips[0]=numeric;strcpy(canonical,name);return 1; }
  int matches=hostslookup(name,ips,canonical);if(matches)return matches;
  if(dnssame(name,"localhost") || dnssame(name,"localhost.")){ips[0]=0x7f000001U;strcpy(canonical,"localhost");return 1;}
  if(!(ns=nameserver())){ h_errno=TRY_AGAIN;return -1; }
  unsigned int seed=(unsigned int)time(0)^(unsigned int)uptime()*2654435761U^((unsigned int)getpid()<<16)^++serial;
  seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;
  int fd=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);
  if(fd<0){h_errno=TRY_AGAIN;return -1;}
  struct sockaddr_in local={.sin_family=AF_INET,.sin_port=htons(49152+(seed&16383))};
  if(bind(fd,(struct sockaddr*)&local,sizeof local)<0){local.sin_port=0;if(bind(fd,(struct sockaddr*)&local,sizeof local)<0) goto fail;}
  struct sockaddr_in dest={.sin_family=AF_INET,.sin_port=htons(53),.sin_addr={htonl(ns)}};
  if(connect(fd,(struct sockaddr*)&dest,sizeof dest)<0) goto fail;
  char qname[DNS_MAX_NAME+1]; unsigned int len=strlen(name);
  if(len && name[len-1]=='.') len--;
  if(!len || len>DNS_MAX_NAME){h_errno=HOST_NOT_FOUND;close(fd);return -1;}
  memcpy(qname,name,len);qname[len]=0;
  unsigned char query[DNS_MAX_PACKET],reply[DNS_MAX_PACKET+1];
  for(int chain=0;chain<8;chain++){
    unsigned int id=(seed+chain*7919)&65535;
    int n=dnsquery(query,qname,id);
    if(n<0){h_errno=HOST_NOT_FOUND;close(fd);return -1;}
    int answered=0;
    for(int attempt=0;attempt<2 && !answered;attempt++){
      if(send(fd,query,n,0)!=n) goto fail;
      unsigned int start=uptime();
      for(;;){
        unsigned int elapsed=(unsigned int)uptime()-start;
        if(elapsed>=2*P9_HZ) break;
        struct pollfd p={fd,POLLIN,0};
        int r=poll(&p,1,(2*P9_HZ-elapsed)*(1000/P9_HZ));
        if(r<0) goto fail;
        if(!r) break;
        if(!(p.revents&POLLIN)) goto fail;
        r=recv(fd,reply,sizeof reply,MSG_DONTWAIT);
        if(r<0){if(errno==EAGAIN) continue;goto fail;}
        int code=0;
        int count=dnsanswer(reply,r,id,qname,ips,canonical,&code);
        if(count<0) continue;
        if(count){close(fd);return count;}
        if(code || dnssame(qname,canonical)){
          h_errno=code==3?HOST_NOT_FOUND:code?TRY_AGAIN:NO_DATA;
          close(fd);return -1;
        }
        strcpy(qname,canonical);answered=1;break;
      }
    }
    if(!answered) goto fail;
  }
fail:
  close(fd);h_errno=TRY_AGAIN;return -1;
}
struct hostent *gethostbyname(const char *name)
{
  static struct hostent h;
  static char canonical[DNS_MAX_NAME+1],*aliases[1],*list[DNS_MAX_ADDR+1];
  static unsigned int addrs[DNS_MAX_ADDR]; unsigned int ips[DNS_MAX_ADDR];
  int n=lookup(name,ips,canonical);
  if(n<0) return 0;
  for(int i=0;i<n;i++){addrs[i]=htonl(ips[i]);list[i]=(char*)&addrs[i];}
  list[n]=0;h.h_name=canonical;h.h_aliases=aliases;h.h_addrtype=AF_INET;h.h_length=4;h.h_addr_list=list;h_errno=0;return &h;
}
void freeaddrinfo(struct addrinfo *p)
{
  while(p){struct addrinfo *next=p->ai_next;free(p->ai_addr);free(p->ai_canonname);free(p);p=next;}
}
int getaddrinfo(const char *name,const char *service,const struct addrinfo *hint,struct addrinfo **out)
{
  if(!out) return EAI_FAIL;
  *out=0;
  int flags=hint?hint->ai_flags:0,family=hint?hint->ai_family:0,type=hint?hint->ai_socktype:0,proto=hint?hint->ai_protocol:0;
  if(flags&~(AI_PASSIVE|AI_CANONNAME|AI_NUMERICHOST|AI_NUMERICSERV)) return EAI_BADFLAGS;
  if(family && family!=AF_INET) return EAI_FAMILY;
  if((type && type!=SOCK_STREAM && type!=SOCK_DGRAM) || (proto && proto!=IPPROTO_TCP && proto!=IPPROTO_UDP) || (type==SOCK_STREAM && proto==IPPROTO_UDP) || (type==SOCK_DGRAM && proto==IPPROTO_TCP)) return EAI_SOCKTYPE;
  if(!type && proto) type=proto==IPPROTO_TCP?SOCK_STREAM:SOCK_DGRAM;
  if(!name && !service) return EAI_NONAME;
  unsigned int port=0;
  if(service){
    const char *s=service;if(!*s) return EAI_SERVICE;
    while(*s){if(*s<'0'||*s>'9'||(port=port*10+*s++-'0')>65535) return EAI_SERVICE;}
  }
  unsigned int ips[DNS_MAX_ADDR];char canonical[DNS_MAX_NAME+1];int n=1;
  if(!name){ ips[0]=flags&AI_PASSIVE?0:0x7f000001U;strcpy(canonical,flags&AI_PASSIVE?"0.0.0.0":"127.0.0.1"); }
  else if(flags&AI_NUMERICHOST){if(ip4parse(name,ips)<0) return EAI_NONAME;strcpy(canonical,name);}
  else if((n=lookup(name,ips,canonical))<0) return h_errno==TRY_AGAIN?EAI_AGAIN:EAI_NONAME;
  struct addrinfo **tail=out;
  for(int i=0;i<n;i++) for(int t=SOCK_STREAM;t<=SOCK_DGRAM;t++){
    if(type && t!=type) continue;
    struct addrinfo *a=calloc(1,sizeof *a);struct sockaddr_in *sin=calloc(1,sizeof *sin);
    if(!a || !sin){free(a);free(sin);freeaddrinfo(*out);*out=0;return EAI_MEMORY;}
    a->ai_flags=flags;a->ai_family=AF_INET;a->ai_socktype=t;a->ai_protocol=t==SOCK_STREAM?IPPROTO_TCP:IPPROTO_UDP;
    a->ai_addrlen=sizeof *sin;a->ai_addr=(struct sockaddr*)sin;
    sin->sin_family=AF_INET;sin->sin_port=htons(port);sin->sin_addr.s_addr=htonl(ips[i]);
    if((flags&AI_CANONNAME) && tail==out){a->ai_canonname=strdup(canonical);if(!a->ai_canonname){freeaddrinfo(a);return EAI_MEMORY;}}
    *tail=a;tail=&a->ai_next;
  }
  return 0;
}
const char *gai_strerror(int e)
{
  switch(e){case 0:return "Success";case EAI_AGAIN:return "Temporary name resolution failure";case EAI_NONAME:return "Name not found";case EAI_MEMORY:return "Out of memory";case EAI_FAMILY:return "Address family not supported";case EAI_SERVICE:return "Service not supported";case EAI_SOCKTYPE:return "Socket type not supported";case EAI_BADFLAGS:return "Invalid flags";default:return "Name resolution failed";}
}
