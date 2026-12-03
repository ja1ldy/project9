/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "../crypto/https-client.h"
#include <stdio.h>
#include <signal.h>
#include <string.h>
#include <stdlib.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>

#define MAX_HEADER 8192
#define MAX_BODY (64UL*1024*1024)

static int
alnum(int c)
{
  return (c>='a' && c<='z') || (c>='A' && c<='Z') || (c>='0' && c<='9');
}

static int
urlparts(const char *url,char host[256],char port[6],const char **path)
{
  if(strncmp(url,"https://",8))return -1;
  url+=8;
  const char *p=url;
  while(alnum(*p) || *p=='.' || *p=='-')p++;
  size_t n=p-url;
  if(!n || n>=256 || !alnum(*url) || !alnum(p[-1]))return -1;
  memcpy(host,url,n);host[n]=0;
  strcpy(port,"443");
  if(*p==':'){
    const char *start=++p;
    unsigned value=0;
    while(*p>='0' && *p<='9'){
      if(p-start==5)return -1;
      value=value*10+*p++-'0';
    }
    if(!value || value>65535)return -1;
    n=p-start;memcpy(port,start,n);port[n]=0;
  }
  if(*p && *p!='/')return -1;
  *path=*p?p:"/";
  for(;*p;p++)if((unsigned char)*p<=32 || (unsigned char)*p>=127 || *p=='#' || *p=='\\')return -1;
  return 0;
}

static int
same(const char *a,const char *b)
{
  while(*a && *b){
    int c=*a++,d=*b++;
    if(c>='A' && c<='Z')c+=32;
    if(d>='A' && d<='Z')d+=32;
    if(c!=d)return 0;
  }
  return !*a && !*b;
}

/* reject ambiguous framing instead of guessing the server's intent */
static const char *
headers(char *s,unsigned long *length,int *chunked)
{
  char *end=strstr(s,"\r\n");
  int known=0,encoding=0;
  if(!end)return "missing HTTP status line";
  *end=0;
  if(strlen(s)<12 || (strncmp(s,"HTTP/1.0 200",12) && strncmp(s,"HTTP/1.1 200",12)) ||
     (s[12] && s[12]!=' ')){
    fprintf(stderr,"pkgfetch: response status: %.80s\n",s);
    return "expected HTTP 200";
  }
  int http11=s[7]=='1';
  s=end+2;
  while(*s){
    end=strstr(s,"\r\n");
    if(!end)return "malformed HTTP header";
    *end=0;
    char *colon=strchr(s,':');
    if(!colon || colon==s)return "malformed HTTP header";
    for(char *p=s;p<colon;p++)
      if(!alnum(*p) && !strchr("!#$%&'*+-.^_`|~",*p))return "invalid HTTP header name";
    *colon=0;
    char *v=colon+1,*tail=end;
    while(*v==' ' || *v=='\t')v++;
    while(tail>v && (tail[-1]==' ' || tail[-1]=='\t'))*--tail=0;
    if(same(s,"Transfer-Encoding")){
      if(!http11 || *chunked || !same(v,"chunked"))return "unsupported Transfer-Encoding";
      *chunked=1;
    }
    if(same(s,"Content-Encoding")){
      if(encoding++ || !same(v,"identity"))return "unsupported Content-Encoding";
    }
    if(same(s,"Content-Length")){
      unsigned long n=0;
      if(known++ || !*v)return "invalid or duplicate Content-Length";
      for(;*v;v++){
        if(*v<'0' || *v>'9' || n>(MAX_BODY-(unsigned)(*v-'0'))/10)return "invalid or oversized Content-Length";
        n=n*10+*v-'0';
      }
      *length=n;
    }
    s=end+2;
  }
  if(known && *chunked)return "conflicting Transfer-Encoding and Content-Length";
  if(!known && !*chunked)return "missing response length or chunked framing";
  return NULL;
}

static int
output(int fd,const char *p,int n)
{
  while(n){
    int r=write(fd,p,n);
    if(r<0 && errno==EINTR)continue;
    if(r<=0)return -1;
    p+=r;n-=r;
  }
  return 0;
}

struct input {
  char *buf;
  size_t pos,used;
  unsigned long received,reported,total;
  int verbose,chunked;
};

static int
fill(struct input *in)
{
  if(in->pos<in->used)return 0;
  int n=httpsread(in->buf,MAX_HEADER);
  if(n<=0)return -1;
  in->pos=0;in->used=n;
  return 0;
}

static int
byte(struct input *in)
{
  if(fill(in)<0)return -1;
  return (unsigned char)in->buf[in->pos++];
}

static void
progress(struct input *in,int final)
{
  if(!in->verbose || (!final && in->received-in->reported<1024UL*1024))return;
  if(in->chunked)fprintf(stderr,"pkgfetch: %lu bytes received\n",in->received);
  else fprintf(stderr,"pkgfetch: %lu / %lu bytes received\n",in->received,in->total);
  in->reported=in->received;
}

static int
copybody(struct input *in,int out,unsigned long n)
{
  while(n){
    if(fill(in)<0)return -1;
    size_t count=in->used-in->pos;
    if(count>n)count=n;
    if(output(out,in->buf+in->pos,count)<0){perror("pkgfetch: write");return -1;}
    in->pos+=count;n-=count;in->received+=count;
    progress(in,0);
  }
  return 0;
}

/* support plain chunks with a bounded total body and framing overhead */
static int
chunks(struct input *in,int out)
{
  unsigned long left=MAX_BODY;
  unsigned count=0;
  for(;;){
    unsigned long n=0;
    int c,digits=0;
    if(++count>65536)return -1;
    while((c=byte(in))!='\r'){
      int d=c>='0' && c<='9'?c-'0':c>='a' && c<='f'?c-'a'+10:c>='A' && c<='F'?c-'A'+10:-1;
      if(d<0 || ++digits>8 || n>MAX_BODY/16)return -1;
      n=n*16+d;
    }
    if(!digits || byte(in)!='\n' || n>left)return -1;
    if(!n){
      /* extensions and trailers are deliberately unsupported */
      return byte(in)=='\r' && byte(in)=='\n' && in->pos==in->used?0:-1;
    }
    if(copybody(in,out,n)<0 || byte(in)!='\r' || byte(in)!='\n')return -1;
    left-=n;
  }
}

int
main(int argc,char **argv)
{
  if(signal(SIGINT,SIG_DFL)==SIG_ERR){fprintf(stderr,"pkgfetch: cannot configure cancellation\n");return 1;}
  const char *ca="/etc/ssl/cert.pem",*path;
  int verbose=argc>1 && !strcmp(argv[1],"-v");
  if(verbose){argc--;argv++;}
  if(argc==6 && !strcmp(argv[1],"-C")){ca=argv[2];argc-=2;argv+=2;}
  char host[256],port[6],part[512];
  if(argc!=4 || strcmp(argv[1],"-o") || !*argv[2] ||
     strlen(argv[2])>=sizeof part-5 || urlparts(argv[3],host,port,&path)<0){
    fprintf(stderr,"usage: pkgfetch [-v] [-C CA-bundle] -o file https://host[:port]/path\n");return 2;
  }
  const char *name=argv[2];
  snprintf(part,sizeof part,"%s.part",name);
  int out=open(part,O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW,0600),status=1;
  if(out<0){perror(part);return 1;}
  static char buf[MAX_HEADER+1];
  size_t used=0,body=0;
  unsigned long length=0;
  int chunked=0;
  const char *error="TLS connection or request failed";
  if(httpsopenpkg(host,path,port,ca)<0)goto done;
  error="incomplete HTTP headers";
  while(used<MAX_HEADER){
    int n=httpsread(buf+used,MAX_HEADER-used);
    if(n<=0)goto done;
    size_t old=used;used+=n;
    for(size_t i=old>3?old-3:0;i+3<used;i++)
      if(!memcmp(buf+i,"\r\n\r\n",4)){body=i+4;break;}
    if(body)break;
  }
  if(!body){error="HTTP headers exceed 8 KiB";goto done;}
  error="invalid HTTP header bytes";
  for(size_t i=0;i<body;i++){
    unsigned char c=buf[i];
    if((c<32 && c!='\r' && c!='\n' && c!='\t') || c>=127 ||
       (c=='\r' && (i+1==body || buf[i+1]!='\n')) ||
       (c=='\n' && (!i || buf[i-1]!='\r')))goto done;
  }
  buf[body-2]=0;
  error=headers(buf,&length,&chunked);
  if(error)goto done;
  struct input in={.buf=buf,.pos=body,.used=used,.total=length,.verbose=verbose,.chunked=chunked};
  error=chunked?"invalid, unsupported or incomplete chunked body":"incomplete or excessive Content-Length body";
  if(chunked){
    if(chunks(&in,out)<0)goto done;
  }else if(copybody(&in,out,length)<0 || in.pos!=in.used)goto done;
  error="output close failed";
  if(close(out)<0){perror(part);out=-1;goto done;}
  out=-1;
  /* publish only a complete response and never replace an existing name */
  error="output publication failed";
  if(link(part,name)<0){perror(name);goto done;}
  progress(&in,1);
  status=0;
done:
  httpsclose();
  if(out>=0)close(out);
  if(unlink(part)<0){perror(part);status=1;error="partial file cleanup failed";}
  if(status)fprintf(stderr,"pkgfetch: %s (TLS error %d)\n",error,httpserror());
  return status;
}
