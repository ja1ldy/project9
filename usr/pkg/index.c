/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "format.h"
#include <bearssl.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <string.h>
#include <errno.h>
#include <time.h>

static char indextext[PKG_TEXT_MAX+1];
static struct package records[PKG_COUNT_MAX];
static unsigned short edges[PKG_COUNT_MAX][32];
static unsigned char edgecount[PKG_COUNT_MAX], color[PKG_COUNT_MAX], nextedge[PKG_COUNT_MAX];
static unsigned short stack[PKG_COUNT_MAX];
static int count;

static int
lower(int c)
{
  return c >= 'a' && c <= 'z';
}

static int
digit(int c)
{
  return c >= '0' && c <= '9';
}

int
pkgname(const char *s)
{
  if(!lower(*s) && !digit(*s))return 0;
  if(strlen(s)>64)return 0;
  for(;*s;s++)if(!lower(*s) && !digit(*s) && *s!='-')return 0;
  return 1;
}

int
pkgversion(const char *s)
{
  if(!digit(*s) || strlen(s)>64)return 0;
  for(;*s;s++)if(!lower(*s) && !digit(*s) && !(*s>='A' && *s<='Z') && !strchr("._+-",*s))return 0;
  return 1;
}

int
pkgdigest(const char *s)
{
  if(strlen(s)!=64)return 0;
  for(;*s;s++)if(!digit(*s) && !(*s>='a' && *s<='f'))return 0;
  return 1;
}

int
pkgdecimal(const char *s, unsigned long max, unsigned long *out)
{
  unsigned long n=0;
  if(!*s || (*s=='0' && s[1]))return -1;
  for(;*s;s++){
    if(!digit(*s) || (unsigned long)(*s-'0')>max || n>(max-(unsigned long)(*s-'0'))/10)return -1;
    n=n*10+(*s-'0');
  }
  *out=n;
  return 0;
}

int
pkgopen(const char *path, unsigned long limit)
{
  struct stat st;
  int fd=open(path,O_RDONLY|O_NOFOLLOW|O_NONBLOCK);
  if(fd<0)return -1;
  if(fstat(fd,&st)<0 || !S_ISREG(st.st_mode) || st.st_size<0 ||
     (unsigned long)st.st_size>limit){close(fd);return -1;}
  return fd;
}

int
pkgread(int fd, void *buf, size_t len)
{
  unsigned char *p=buf;
  while(len){
    ssize_t n=read(fd,p,len);
    if(n<0 && errno==EINTR)continue;
    if(n<=0)return -1;
    p+=n;len-=n;
  }
  return 0;
}

static int
load(const char *path, void *buf, unsigned long max)
{
  int fd=pkgopen(path,max), result=-1;
  struct stat st;
  unsigned char extra;
  ssize_t n;
  if(fd<0)return -1;
  if(fstat(fd,&st)<0 || st.st_size<0 || (unsigned long)st.st_size>max ||
     pkgread(fd,buf,st.st_size)<0)goto done;
  do {n=read(fd,&extra,1);}while(n<0 && errno==EINTR);
  if(n==0)result=st.st_size;
done:
  if(close(fd)<0)result=-1;
  return result;
}

char *
pkgline(char **cursor)
{
  char *s=*cursor, *p;
  if(!*s)return NULL;
  for(p=s;*p && *p!='\n';p++)
    if(p-s>=4095 || (*p!='\t' && ((unsigned char)*p<32 || (unsigned char)*p>126)))return NULL;
  if(*p!='\n' || p==s)return NULL;
  *p=0;*cursor=p+1;
  return s;
}

int
pkgfields(char *s, char **v, int n)
{
  if(!s)return -1;
  for(int i=0;i<n;i++){
    char *p=strchr(s,'\t');
    if(!*s || (i==n-1 ? p!=NULL : p==NULL))return -1;
    if(p)*p=0;
    if(!*s)return -1;
    v[i]=s;
    if(p)s=p+1;
  }
  return 0;
}

static int
lookup(const char *name)
{
  int lo=0,hi=count;
  while(lo<hi){
    int mid=lo+(hi-lo)/2, cmp=strcmp(name,records[mid].name);
    if(!cmp)return mid;
    if(cmp<0)hi=mid;else lo=mid+1;
  }
  return -1;
}

static int
resolve(int i)
{
  char name[65],version[65],previous[65]="";
  const char *p=records[i].deps;
  if(!strcmp(p,"-"))return 0;
  for(;;){
    const char *eq=strchr(p,'='), *end=strchr(p,',');
    size_t a,b;
    if(!eq || (end && eq>end))return -1;
    if(!end)end=p+strlen(p);
    a=eq-p;b=end-eq-1;
    if(!a || a>64 || !b || b>64 || edgecount[i]==32)return -1;
    memcpy(name,p,a);name[a]=0;memcpy(version,eq+1,b);version[b]=0;
    if(!pkgname(name) || !pkgversion(version) || strcmp(previous,name)>=0)return -1;
    int j=lookup(name);
    if(j<0 || j==i || strcmp(records[j].version,version))return -1;
    edges[i][edgecount[i]++]=j;strcpy(previous,name);
    if(!*end)return 0;
    p=end+1;
  }
}

static int
acyclic(void)
{
  for(int i=0;i<count;i++){
    if(color[i])continue;
    int depth=0;
    stack[depth++]=i;color[i]=1;
    while(depth){
      int j=stack[depth-1];
      if(nextedge[j]==edgecount[j]){color[j]=2;depth--;continue;}
      int k=edges[j][nextedge[j]++];
      if(color[k]==1)return -1;
      if(!color[k]){stack[depth++]=k;color[k]=1;}
    }
  }
  return 0;
}

static void
hex(char out[65], const unsigned char digest[32])
{
  static const char digits[]="0123456789abcdef";
  for(int i=0;i<32;i++){
    out[2*i]=digits[digest[i]>>4];out[2*i+1]=digits[digest[i]&15];
  }
  out[64]=0;
}

int
pkgindex(const char *channel, const char *keyfile, const char *sigfile,
         const char *path, const char *name, struct package *out, struct repository *repo)
{
  unsigned char modulus[384], sig[384], digest[32], got[32], exponent[]={1,0,1};
  br_rsa_public_key key={modulus,sizeof modulus,exponent,sizeof exponent};
  br_sha256_context hash;
  char *p=indextext,*v[6];
  unsigned long generation,expires;
  time_t now=time(NULL);
  int len=load(path,indextext,PKG_TEXT_MAX);
  if((strcmp(channel,"current") && strcmp(channel,"stable")) || !pkgname(name) || len<7 ||
     memchr(indextext,0,len) || load(keyfile,modulus,sizeof modulus)!=(int)sizeof modulus ||
     !(modulus[0]&128) || !(modulus[383]&1) || load(sigfile,sig,sizeof sig)!=(int)sizeof sig)return -1;
  br_sha256_init(&hash);br_sha256_update(&hash,indextext,len);br_sha256_out(&hash,digest);
  if(!br_rsa_i31_pkcs1_vrfy(sig,sizeof sig,BR_HASH_OID_SHA256,sizeof got,&key,got) || memcmp(got,digest,32))return -1;
  indextext[len]=0;
  char *line=pkgline(&p);
  if(!line || strcmp(line,"P9PKG1") || pkgfields(pkgline(&p),v,6)<0 || strcmp(v[0],"repo") ||
     strcmp(v[1],channel) || strcmp(v[2],"i386") || strcmp(v[3],"p9-i386-1") ||
     pkgdecimal(v[4],2147483647UL,&generation)<0 || !generation ||
     pkgdecimal(v[5],2147483647UL,&expires)<0 || now<1577836800L || (unsigned long)now>=expires)return -1;
  count=0;memset(edgecount,0,sizeof edgecount);memset(color,0,sizeof color);memset(nextedge,0,sizeof nextedge);
  while(*p){
    unsigned long bytes;
    if(count==PKG_COUNT_MAX || pkgfields(pkgline(&p),v,6)<0 || strcmp(v[0],"pkg") ||
       !pkgname(v[1]) || !pkgversion(v[2]) || pkgdecimal(v[3],PKG_ARCHIVE_MAX,&bytes)<0 || !bytes ||
       !pkgdigest(v[4]) || (count && strcmp(records[count-1].name,v[1])>=0))return -1;
    records[count++]=(struct package){v[1],v[2],v[4],v[5],bytes};
  }
  for(int i=0;i<count;i++)if(resolve(i)<0)return -1;
  if(acyclic()<0)return -1;
  int i=lookup(name);
  if(i<0)return -1;
  *out=records[i];
  repo->generation=generation;
  hex(repo->indexdigest,digest);
  br_sha256_init(&hash);br_sha256_update(&hash,modulus,sizeof modulus);br_sha256_out(&hash,got);
  hex(repo->keydigest,got);
  return 0;
}
