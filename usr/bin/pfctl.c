/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include <stdio.h>
#include <unistd.h>
#include <fcntl.h>
#include <string.h>
#include <errno.h>
#include <sys/stat.h>
#include <project9/p9pf.h>
#include "pfparse.h"

extern int pfctl(int, struct pf_status *);

static int
request(int op, struct pf_status *status)
{
  int result=pfctl(op,status);
  if(result<0){
    fprintf(stderr,"pfctl: %s\n",strerror(-result));
    return -1;
  }
  return 0;
}

static const char *
protocol(unsigned int value)
{
  switch(value){
  case PF_TCP:return "tcp";
  case PF_UDP:return "udp";
  case PF_ICMP:return "icmp";
  default:return "any";
  }
}

static void
show(const struct pf_status *status)
{
  printf("pf: %s\n",status->config.enabled?"enabled":"disabled");
  printf("new flow default: block in, pass out\n");
  printf("rules: %u  passed: %u  blocked: %u  state full: %u  udp states: %u\n",
         status->config.count,status->passed,status->blocked,status->full,status->udp_states);
  for(unsigned int i=0;i<status->config.count;i++){
    const struct pf_rule *r=&status->config.rules[i];
    printf("%s %s %s",r->action==PF_PASS?"pass":"block",
           r->direction==PF_IN?"in":"out",protocol(r->protocol));
    if(r->port)printf(" %u",r->port);
    putchar('\n');
  }
}

static int
load(const char *path, struct pf_config *config)
{
  char text[PF_FILE_MAX+1];
  struct stat st;
  unsigned int size=0,line;
  int fd=open(path,O_RDONLY|O_NOFOLLOW);
  if(fd<0){perror(path);return -1;}
  if(fstat(fd,&st)<0 || !S_ISREG(st.st_mode) || st.st_uid || (st.st_mode&022) ||
     st.st_size<0 || st.st_size>PF_FILE_MAX){
    fprintf(stderr,"pfctl: unsafe or oversized configuration: %s\n",path);
    close(fd);return -1;
  }
  while(size<sizeof text){
    int n=read(fd,text+size,sizeof text-size);
    if(n<0 && errno==EINTR)continue;
    if(n<0){perror(path);close(fd);return -1;}
    if(!n)break;
    size+=n;
  }
  close(fd);
  if(pfparse(text,size,config,&line)<0){
    fprintf(stderr,"pfctl: invalid configuration: %s:%u\n",path,line);
    return -1;
  }
  return 0;
}

int
main(int argc, char **argv)
{
  struct pf_status status;
  if(argc==3 && !strcmp(argv[1],"-f")){
    memset(&status,0,sizeof status);
    if(load(argv[2],&status.config)<0 || request(PF_SET,&status)<0)return 1;
  } else if(argc==2 && (!strcmp(argv[1],"-s") || !strcmp(argv[1],"-e") || !strcmp(argv[1],"-d"))){
    if(request(PF_GET,&status)<0)return 1;
    if(strcmp(argv[1],"-s")){
      status.config.enabled=argv[1][1]=='e';
      if(request(PF_SET,&status)<0)return 1;
    }
  } else {
    fprintf(stderr,"usage: pfctl -s | -e | -d | -f file\n");
    return 2;
  }
  show(&status);
  return 0;
}
