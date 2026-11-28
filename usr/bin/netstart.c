/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include <stdio.h>
#include "netif.h"
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/ioctl.h>
#include <project9/netdev.h>
#include <project9/ip4.h>
#include <project9/ip4wire.h>

static int logsetup(void)
{
  const char *path="/var/netstart.log";
  struct stat st;
  int fd=open(path,O_WRONLY|O_APPEND|O_NOFOLLOW);
  if(fd<0) fd=open(path,O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW,0600);
  if(fd<0)return -1;
  if(fstat(fd,&st)<0 || !S_ISREG(st.st_mode) || st.st_uid || st.st_nlink!=1 || (st.st_mode&077)){
    close(fd);return -1;
  }
  if(dup2(fd,1)<0 || dup2(fd,2)<0){close(fd);return -1;}
  if(fd>2)close(fd);
  return 0;
}

int main(void)
{
  if(getuid()){fprintf(stderr,"netstart: root required\n");return 1;}
  FILE *f=fopen("/etc/net.conf","r");
  if(!f)return 0;
  char line[160],mode[16],a[16],m[16],g[16],d[16],extra[2];int n=0;
  while(fgets(line,sizeof line,f)){
    char *comment=strchr(line,'#');if(comment)*comment=0;
    n=sscanf(line,"%15s %15s %15s %15s %15s %1s",mode,a,m,g,d,extra);
    if(n>0)break;
  }
  fclose(f);
  if(n<=0 || (n==1 && !strcmp(mode,"manual")))return 0;
  if(logsetup()<0){fprintf(stderr,"netstart: cannot open secure network log\n");return 1;}
  const char *name=0;struct netinfo ni;int fd=netif_open(0,&name,O_RDONLY);
  if(fd<0)return 0;
  int r=ioctl(fd,NETIOINFO,&ni);close(fd);if(r<0)return 0;
  if(n==1 && !strcmp(mode,"dhcp")){
    execl("/bin/dhclient","dhclient","-b",name,(char*)0);
    perror("netstart: dhclient");return 1;
  }
  struct ip4config c={.flags=IP4_ACTIVE};
  if(n!=5 || strcmp(mode,"static") || ip4parse(a,&c.address)<0 || ip4parse(m,&c.mask)<0 || ip4parse(g,&c.gateway)<0 || ip4parse(d,&c.dns)<0){
    fprintf(stderr,"netstart: invalid /etc/net.conf\n");return 1;
  }
  if(p9_ip4config(IP4_SET,&c)<0){perror("netstart");return 1;}
  printf("netstart: static IPv4 configured on %s\n",name);return 0;
}
