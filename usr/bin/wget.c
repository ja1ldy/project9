/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "netclient.h"
#include <string.h>
#include <stdlib.h>
#include <poll.h>
#include <fcntl.h>


static int input(int fd,char *buf,int n)
{
  for(;;){struct pollfd p={fd,POLLIN,0};int r=poll(&p,1,15000);
    if(!r){errno=ETIMEDOUT;return -1;}
    if(r<0){if(errno==EINTR)continue;return -1;}
    r=read(fd,buf,n);if(r<0 && errno==EINTR)continue;return r;
  }
}
static int prefix(const char *s,const char *p)
{
  while(*p){unsigned char a=*s++,b=*p++;if(a>='A' && a<='Z')a+=32;if(b>='A' && b<='Z')b+=32;if(a!=b)return 0;}
  return 1;
}
static int clean(const char *s){if(!*s)return 0;for(;*s;s++)if((unsigned char)*s<=32 || (unsigned char)*s>=127)return 0;return 1;}
static int usage(void){fprintf(stderr,"usage: wget -O file http://host[:port]/path\n       use -O - for stdout\n");return 2;}
int main(int argc,char **argv)
{
  if(argc!=4 || strcmp(argv[1],"-O") || strncmp(argv[3],"http://",7))return usage();
  static char host[256],port[6]="80",req[2048],header[8193],buf[2048];
  const char *url=argv[3]+7,*path=strchr(url,'/');size_t n=path?(size_t)(path-url):strlen(url);
  if(!n || n>=sizeof host)return usage();
  memcpy(host,url,n);host[n]=0;if(!path)path="/";
  char *colon=strchr(host,':');if(colon){*colon++=0;if(!*colon || strlen(colon)>=sizeof port)return usage();for(char *p=colon;*p;p++)if(*p<'0'||*p>'9')return usage();strcpy(port,colon);if(!atoi(port)||atoi(port)>65535)return usage();}
  if(!clean(host)||!clean(path)||(strchr(host,'@') || strchr(host,'?') || strchr(host,'#') || strchr(host,'[') || strchr(host,']'))||strchr(path,'#'))return usage();
  int size=snprintf(req,sizeof req,"GET %s HTTP/1.0\r\nHost: %s:%s\r\nConnection: close\r\n\r\n",path,host,port);
  if(size<0 || size>=(int)sizeof req)return usage();
  int fd=netconnect(host,port),out=-1,status=1,created=0;
  if(fd<0)return 1;
  if(writeall(fd,req,size)<0){perror("wget: request");goto done;}
  size_t used=0;char *end=0;
  while(used<sizeof header-1){int r=input(fd,header+used,sizeof header-1-used);if(r<=0){fprintf(stderr,"wget: incomplete response headers\n");goto done;}used+=r;header[used]=0;end=strstr(header,"\r\n\r\n");if(end)break;}
  if(!end){fprintf(stderr,"wget: response headers too large\n");goto done;}
  size_t body=(size_t)(end-header)+4;*end=0;
  int code=0;char *line=strstr(header,"\r\n");
  if(strlen(header)>=12 && (header[7]=='0' || header[7]=='1') && header[8]==' ' && header[9]>='0' && header[9]<='9' && header[10]>='0' && header[10]<='9' && header[11]>='0' && header[11]<='9')code=(header[9]-'0')*100+(header[10]-'0')*10+header[11]-'0';
  if(strncmp(header,"HTTP/1.",7) || code!=200){fprintf(stderr,"wget: HTTP status %d (only 200 supported)\n",code);goto done;}
  unsigned long length=0;int known=0;
  while(line){line+=2;char *next=strstr(line,"\r\n");if(next)*next=0;
    if(prefix(line,"Transfer-Encoding:")){fprintf(stderr,"wget: transfer encoding unsupported\n");goto done;}
    if(prefix(line,"Content-Length:")){
      char *p=line+15,*tail;while(*p==' '||*p=='\t')p++;
      if(*p<'0'||*p>'9'){fprintf(stderr,"wget: invalid length\n");goto done;}
      errno=0;unsigned long value=strtoul(p,&tail,10);while(*tail==' '||*tail=='\t')tail++;
      if(errno || *tail || (known && value!=length)){fprintf(stderr,"wget: invalid length\n");goto done;}known=1;length=value;
    }
    line=next;
  }
  if(!strcmp(argv[2],"-"))out=1;
  else {out=open(argv[2],O_WRONLY|O_CREAT|O_EXCL,0666);if(out<0){perror("wget: output");goto done;}created=1;}
  unsigned long received=used-body;
  if(known && received>length){fprintf(stderr,"wget: excess body\n");goto done;}
  if(writeall(out,header+body,(int)received)<0){perror("wget: output");goto done;}
  while(!known || received<length){int r=input(fd,buf,sizeof buf);if(r<0){perror("wget: read");goto done;}if(!r)break;
    if((known && (unsigned long)r>length-received) || received+(unsigned long)r<received){fprintf(stderr,"wget: excess body\n");goto done;}
    if(writeall(out,buf,r)<0){perror("wget: output");goto done;}received+=r;
  }
  if(known && received!=length){fprintf(stderr,"wget: truncated body\n");goto done;}
  status=0;
done:
  if(created){if(close(out)<0)status=1;if(status)unlink(argv[2]);}
  close(fd);return status;
}
