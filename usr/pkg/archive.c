/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "format.h"
#include <bearssl.h>
#include <zlib.h>
#include <unistd.h>
#include <errno.h>
#include <string.h>
#include <stdio.h>

struct stream {
  z_stream z;
  br_sha256_context hash;
  unsigned long input, output, limit;
  int fd, ended;
  unsigned char buf[4096];
};

static struct stream stream;
static char manifest[PKG_TEXT_MAX+1];
static char *paths[PKG_COUNT_MAX];
static unsigned char dirs[PKG_COUNT_MAX];
static unsigned char block[4096];
static unsigned long payloadbytes, processed;
static int files;

static int
zero(const unsigned char *p, size_t n)
{
  while(n--)if(*p++)return 0;
  return 1;
}

static int
fill(struct stream *s)
{
  if(pkgcancelled)return -1;
  ssize_t n;
  do {n=read(s->fd,s->buf,sizeof s->buf);}while(n<0 && errno==EINTR);
  if(n<0 || (unsigned long)n>s->limit-s->input)return -1;
  if(!n)return 0;
  s->input+=n;br_sha256_update(&s->hash,s->buf,n);
  s->z.next_in=s->buf;s->z.avail_in=n;
  return 1;
}

static int
pull(struct stream *s, void *buf, unsigned int len)
{
  if(pkgcancelled)return -1;
  s->z.next_out=buf;s->z.avail_out=len;
  while(s->z.avail_out && !s->ended){
    if(!s->z.avail_in && fill(s)!=1)return -1;
    unsigned int before=s->z.avail_out, in=s->z.avail_in;
    int r=inflate(&s->z,Z_NO_FLUSH);
    unsigned int produced=before-s->z.avail_out;
    if(produced>PKG_EXPANDED_MAX-s->output)return -1;
    s->output+=produced;
    if(r==Z_STREAM_END)s->ended=1;
    else if(r!=Z_OK || (!produced && in==s->z.avail_in))return -1;
  }
  return len-s->z.avail_out;
}

static int
exact(struct stream *s, void *buf, unsigned int n)
{
  return pull(s,buf,n)==(int)n ? 0 : -1;
}

static int
octal(const unsigned char *p, size_t len, unsigned long max, unsigned long *out)
{
  unsigned long n=0;
  int seen=0;
  while(len && *p==' '){p++;len--;}
  while(len && *p>='0' && *p<='7'){
    unsigned long d=*p-'0';
    if(d>max || n>(max-d)/8)return -1;
    n=n*8+d;seen=1;p++;len--;
  }
  while(len){if(*p && *p!=' ')return -1;p++;len--;}
  if(!seen)return -1;
  *out=n;return 0;
}

static int
header(unsigned char *b, char path[101], int *dir, unsigned long *mode, unsigned long *bytes)
{
  unsigned long sum=0,want,uid,gid;
  size_t len=0;
  if(memcmp(b+257,"ustar\0" "00",8) || !zero(b+345,155) || !zero(b+157,100) ||
     octal(b+148,8,0777777,&want)<0 || octal(b+100,8,0777,mode)<0 ||
     octal(b+108,8,0,&uid)<0 || octal(b+116,8,0,&gid)<0 ||
     octal(b+124,12,PKG_EXPANDED_MAX,bytes)<0)return -1;
  for(int i=0;i<512;i++)sum+=i>=148 && i<156 ? ' ' : b[i];
  if(sum!=want)return -1;
  *dir=b[156]=='5';
  if(!*dir && b[156]!='0' && b[156]!=0)return -1;
  if(*dir ? (*mode!=0755 || *bytes) : (*mode!=0644 && *mode!=0755))return -1;
  while(len<100 && b[len])len++;
  if(!len || !zero(b+len,100-len))return -1;
  if(*dir && b[len-1]=='/')len--;
  memcpy(path,b,len);path[len]=0;
  return 0;
}

static int
alnum(int c)
{
  return (c>='a' && c<='z') || (c>='A' && c<='Z') || (c>='0' && c<='9');
}

int
pkgpath(const char *p)
{
  if(strlen(p)>100 || strncmp(p,"usr/local",9) || (p[9] && p[9]!='/'))return 0;
  for(;;){
    if(!alnum(*p))return 0;
    for(;*p && *p!='/';p++)if(!alnum(*p) && !strchr("._+-",*p))return 0;
    if(!*p)return 1;
    p++;
  }
}

static int
parent(const char *path, int count)
{
  char name[101];
  if(!strcmp(path,"usr/local"))return count==0;
  strcpy(name,path);*strrchr(name,'/')=0;
  int lo=0,hi=count;
  while(lo<hi){
    int mid=lo+(hi-lo)/2,cmp=strcmp(name,paths[mid]);
    if(!cmp)return dirs[mid];
    if(cmp<0)hi=mid;else lo=mid+1;
  }
  return 0;
}

static int
padding(struct stream *s, unsigned long bytes)
{
  unsigned int n=(512-bytes%512)%512;
  return exact(s,block,n)==0 && zero(block,n) ? 0 : -1;
}

static int
matchdigest(const unsigned char *digest, const char *hex)
{
  static const char digits[]="0123456789abcdef";
  for(int i=0;i<32;i++)if(hex[2*i]!=digits[digest[i]>>4] || hex[2*i+1]!=digits[digest[i]&15])return 0;
  return 1;
}

static int
payload(struct stream *s, unsigned long bytes, const char *hex, int fd)
{
  br_sha256_context hash;
  unsigned char digest[32];
  unsigned long remaining=bytes;
  br_sha256_init(&hash);
  while(remaining){
    unsigned int n=remaining>sizeof block ? sizeof block : remaining;
    if(exact(s,block,n)<0 || (fd>=0 && pkgwrite(fd,block,n)<0))return -1;
    br_sha256_update(&hash,block,n);remaining-=n;
    unsigned long before=processed;
    processed+=n;
    if(processed/(1024*1024)!=before/(1024*1024))
      fprintf(stderr,"pkgplan: %lu MiB payload %s\n",processed/(1024*1024),fd>=0?"staged":"verified");
  }
  br_sha256_out(&hash,digest);
  return matchdigest(digest,hex) ? padding(s,bytes) : -1;
}

static int
validate(struct stream *s, const struct package *pkg, int install, int *entries)
{
  char path[101], *p=manifest, *v[6], *line;
  unsigned long mode,bytes,expected;
  int dir,count=0;
  if(exact(s,block,512)<0 || header(block,path,&dir,&mode,&bytes)<0 || dir ||
     strcmp(path,"+MANIFEST") || bytes>PKG_TEXT_MAX || !bytes ||
     exact(s,manifest,bytes)<0 || memchr(manifest,0,bytes) || padding(s,bytes)<0)return -1;
  if(install && pkgstagerecord(manifest,bytes)<0)return -1;
  manifest[bytes]=0;
  line=pkgline(&p);
  if(!line || strcmp(line,"P9META1") || pkgfields(pkgline(&p),v,6)<0 || strcmp(v[0],"pkg") ||
     strcmp(v[1],pkg->name) || strcmp(v[2],pkg->version) || strcmp(v[3],"i386") ||
     strcmp(v[4],"p9-i386-1") || strcmp(v[5],pkg->deps))return -1;
  while(*p){
    line=pkgline(&p);
    if(!line || count==PKG_COUNT_MAX || exact(s,block,512)<0 || header(block,path,&dir,&mode,&bytes)<0)return -1;
    if(pkgfields(line,v,dir?3:5)<0 || strcmp(v[0],dir?"d":"f") ||
       strcmp(v[1],mode==0755?"0755":"0644"))return -1;
    char *name=v[dir?2:4];
    if(!pkgpath(name) || strcmp(path,name) || (!dir && !strcmp(name,"usr/local")) ||
       (count && strcmp(paths[count-1],name)>=0) || !parent(name,count))return -1;
    paths[count]=name;dirs[count++]=dir;
    if(!dir){
      if(pkgdecimal(v[2],PKG_EXPANDED_MAX,&expected)<0 || bytes!=expected || !pkgdigest(v[3]))return -1;
      payloadbytes+=bytes;files++;
      int fd=install?pkgstagefile(count-1,mode):-1;
      if(install && fd<0)return -1;
      int r=payload(s,bytes,v[3],fd);
      if(fd>=0 && pkgstageclose(fd)<0)r=-1;
      if(r<0)return -1;
    }
  }
  if(!count || exact(s,block,1024)<0 || !zero(block,1024))return -1;
  while(!s->ended){
    int n=pull(s,block,sizeof block);
    if(n<0 || !zero(block,n))return -1;
  }
  /* reject concatenated gzip members and bytes outside the signed stream */
  if(s->z.avail_in || fill(s)!=0 || s->input!=pkg->bytes || s->output%512)return -1;
  unsigned char digest[32];
  br_sha256_out(&s->hash,digest);
  *entries=count;
  return matchdigest(digest,pkg->digest) ? 0 : -1;
}

static int
authenticate(struct stream *s, const struct package *pkg)
{
  unsigned char digest[32];
  int n;
  while((n=fill(s))>0){}
  br_sha256_out(&s->hash,digest);
  if(n<0 || s->input!=pkg->bytes || !matchdigest(digest,pkg->digest) || lseek(s->fd,0,SEEK_SET)!=0)return -1;
  s->input=0;s->z.avail_in=0;br_sha256_init(&s->hash);
  return 0;
}

int
pkgarchive(const char *path, const struct package *pkg, int install)
{
  struct stream *s=&stream;
  memset(s,0,sizeof *s);
  s->fd=pkgopen(path,pkg->bytes);
  if(s->fd<0)return -1;
  s->limit=pkg->bytes;br_sha256_init(&s->hash);
  int result=-1,entries=0;
  files=0;payloadbytes=processed=0;
  fprintf(stderr,"pkgplan: checking archive sha256 and manifest\n");
  if(install && pkgstagebegin(pkg)<0){close(s->fd);return -1;}
  if(authenticate(s,pkg)==0 && inflateInit2(&s->z,15+16)==Z_OK){
    fprintf(stderr,"pkgplan: %s authenticated archive\n",install?"staging":"validating");
    result=validate(s,pkg,install,&entries);
    if(inflateEnd(&s->z)!=Z_OK)result=-1;
  }
  if(close(s->fd)<0 || pkgcancelled)result=-1;
  if(result==0)fprintf(stderr,"pkgplan: validated %d files, %d directories, %lu payload bytes\n",files,entries-files,payloadbytes);
  if(install){
    if(result==0){
      fprintf(stderr,"pkgplan: checking ownership and publishing files under /usr/local\n");
      result=pkgpublish(pkg,paths,dirs,entries);
      if(result==0){
        fprintf(stderr,"pkgplan: registered %s-%s in the installed database\n",pkg->name,pkg->version);
        if(pkgcancelled)fprintf(stderr,"pkgplan: publication completed safely after interrupt\n");
      }
    }
    if(pkgstagefinish(result==0)<0)result=-1;
  }
  return result;
}
