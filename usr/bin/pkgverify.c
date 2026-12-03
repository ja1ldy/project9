/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include <bearssl.h>
#include <stdio.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <errno.h>

#define RSA_BYTES 384
#define MAX_INDEX (1024UL*1024)

static int
regular(const char *path,unsigned long limit)
{
  struct stat st;
  int fd=open(path,O_RDONLY|O_NOFOLLOW|O_NONBLOCK);
  if(fd<0)return -1;
  if(fstat(fd,&st)<0 || !S_ISREG(st.st_mode) || st.st_size<0 ||
     (unsigned long)st.st_size>limit){close(fd);return -1;}
  return fd;
}

static int
fixed(const char *path,unsigned char *buf,size_t len)
{
  int fd=regular(path,len),status=-1;
  if(fd<0)return -1;
  size_t pos=0;
  while(pos<len){
    int n=read(fd,buf+pos,len-pos);
    if(n<0 && errno==EINTR)continue;
    if(n<=0)goto done;
    pos+=n;
  }
  unsigned char extra;
  int n;
  do {n=read(fd,&extra,1);}while(n<0 && errno==EINTR);
  if(!n)status=0;
done:
  if(close(fd)<0)status=-1;
  return status;
}

static int
hashindex(const char *path,unsigned char digest[32])
{
  static unsigned char buf[4096];
  static const char magic[]="P9PKG1\n";
  unsigned long total=0;
  br_sha256_context ctx;
  int fd=regular(path,MAX_INDEX),status=-1;
  if(fd<0)return -1;
  br_sha256_init(&ctx);
  for(;;){
    int n=read(fd,buf,sizeof buf);
    if(n<0 && errno==EINTR)continue;
    if(n<0 || (unsigned long)n>MAX_INDEX-total)goto done;
    if(!n)break;
    for(int i=0;i<n && total+(unsigned)i<sizeof magic-1;i++)
      if(buf[i]!=(unsigned char)magic[total+i])goto done;
    total+=n;br_sha256_update(&ctx,buf,n);
  }
  if(total<sizeof magic-1)goto done;
  br_sha256_out(&ctx,digest);status=0;
done:
  if(close(fd)<0)status=-1;
  return status;
}

int
main(int argc,char **argv)
{
  if(argc!=4){fprintf(stderr,"usage: pkgverify trusted-key PACKAGES.sig PACKAGES\n");return 2;}
  unsigned char modulus[RSA_BYTES],sig[RSA_BYTES],digest[32],got[32];
  unsigned char exponent[]={1,0,1};
  br_rsa_public_key key={modulus,sizeof modulus,exponent,sizeof exponent};
  if(fixed(argv[1],modulus,sizeof modulus)<0 || !(modulus[0]&128) ||
     !(modulus[sizeof modulus-1]&1) || fixed(argv[2],sig,sizeof sig)<0 ||
     hashindex(argv[3],digest)<0 ||
     !br_rsa_i31_pkcs1_vrfy(sig,sizeof sig,BR_HASH_OID_SHA256,sizeof got,&key,got) ||
     memcmp(got,digest,sizeof got)){
    fprintf(stderr,"pkgverify: signature or input rejected\n");return 1;
  }
  puts("pkgverify: signature valid");
  return 0;
}
