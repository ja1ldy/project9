/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "../bin/netclient.h"
#include "https-client.h"
#include <bearssl.h>
#include <stdlib.h>
#include <string.h>
#include <poll.h>
#include <signal.h>
#include <time.h>

#define MAX_ROOTS 256
#define MAX_DN 4096
static br_x509_trust_anchor roots[MAX_ROOTS];
static size_t nr;
static br_ssl_client_context client;
static br_x509_minimal_context verifier;
static unsigned char iobuf[BR_SSL_BUFSIZE_BIDI];
struct dn_buffer { unsigned char data[MAX_DN]; size_t len; int overflow; };
static void append_dn(void *ctx, const void *data, size_t len)
{
  struct dn_buffer *d=ctx;
  if(len>sizeof d->data-d->len){d->overflow=1;return;}
  memcpy(d->data+d->len,data,len);d->len+=len;
}
static void decode_cert(void *ctx,const void *data,size_t len)
{
  br_x509_decoder_push(ctx,data,len);
}
static unsigned char *copy_bytes(const unsigned char *data,size_t len)
{
  unsigned char *p=malloc(len);
  if(p)memcpy(p,data,len);
  return p;
}
static int add_root(br_x509_decoder_context *decoder,struct dn_buffer *dn)
{
  br_x509_pkey *pk=br_x509_decoder_get_pkey(decoder);
  if(!pk || dn->overflow || !dn->len || !br_x509_decoder_isCA(decoder) || nr==MAX_ROOTS)return -1;
  br_x509_trust_anchor *a=&roots[nr];
  a->dn.data=copy_bytes(dn->data,dn->len);a->dn.len=dn->len;
  if(!a->dn.data)return -1;
  a->flags=BR_X509_TA_CA;
  a->pkey.key_type=pk->key_type;
  if(pk->key_type==BR_KEYTYPE_RSA){
    a->pkey.key.rsa=pk->key.rsa;
    a->pkey.key.rsa.n=copy_bytes(pk->key.rsa.n,pk->key.rsa.nlen);
    a->pkey.key.rsa.e=copy_bytes(pk->key.rsa.e,pk->key.rsa.elen);
    if(!a->pkey.key.rsa.n || !a->pkey.key.rsa.e)return -1;
  }else if(pk->key_type==BR_KEYTYPE_EC){
    a->pkey.key.ec=pk->key.ec;
    a->pkey.key.ec.q=copy_bytes(pk->key.ec.q,pk->key.ec.qlen);
    if(!a->pkey.key.ec.q)return -1;
  }else return -1;
  nr++;return 0;
}
static int read_roots(const char *file)
{
  FILE *f=fopen(file,"r");if(!f){perror(file);return -1;}
  br_pem_decoder_context pem;
  br_x509_decoder_context decoder;
  struct dn_buffer dn;
  unsigned char buf[1024];size_t n;
  int active=0,err=0;
  br_pem_decoder_init(&pem);
  while(!err && (n=fread(buf,1,sizeof buf,f))!=0){
    size_t pos=0;
    while(pos<n && !err){
      size_t used=br_pem_decoder_push(&pem,buf+pos,n-pos);pos+=used;
      int event=br_pem_decoder_event(&pem);
      switch(event){
      case BR_PEM_BEGIN_OBJ:
        if(active || strcmp(br_pem_decoder_name(&pem),"CERTIFICATE")){err=1;break;}
        active=1;dn.len=0;dn.overflow=0;
        br_x509_decoder_init(&decoder,append_dn,&dn);
        br_pem_decoder_setdest(&pem,decode_cert,&decoder);break;
      case BR_PEM_END_OBJ:
        if(!active || add_root(&decoder,&dn)<0)err=1;
        active=0;break;
      case BR_PEM_ERROR:err=1;break;
      default:if(!used)err=1;break;
      }
    }
  }
  if(ferror(f))err=1;
  fclose(f);
  if(err || active || !nr){fprintf(stderr,"httpsget: invalid or unsupported CA bundle\n");return -1;}
  return 0;
}
static int wait_fd(int fd,short events)
{
  struct pollfd p={fd,events,0};int n;
  do { n=poll(&p,1,15000); } while(n<0 && errno==EINTR);
  if(n<=0 || (p.revents & (POLLERR|POLLNVAL)))return -1;
  return 0;
}
static int tls_read(void *ctx,unsigned char *data,size_t len)
{
  int fd=*(int*)ctx,n;
  if(wait_fd(fd,POLLIN)<0)return -1;
  do {n=read(fd,data,len);}while(n<0 && errno==EINTR);
  return n>0?n:-1;
}
static int tls_write(void *ctx,const unsigned char *data,size_t len)
{
  int fd=*(int*)ctx,n;
  if(wait_fd(fd,POLLOUT)<0)return -1;
  do {n=write(fd,data,len);}while(n<0 && errno==EINTR);
  return n>0?n:-1;
}
static int clean(const char *s)
{
  if(!*s)return 0;
  for(;*s;s++)if((unsigned char)*s<=32 || (unsigned char)*s>=127)return 0;
  return 1;
}
static int fd=-1;
static br_sslio_context io;

static int
openrequest(const char *host,const char *path,const char *port,const char *cafile,int package)
{
  char request[1024];
  if(!clean(host)||!clean(path)||!clean(port)||*path!='/'){fprintf(stderr,"httpsget: invalid request\n");return -1;}
  int n=snprintf(request,sizeof request,"GET %s HTTP/1.%d\r\nHost: %s:%s\r\nUser-Agent: Project9-httpsget/1.0\r\n%sConnection: close\r\n\r\n",path,package,host,port,package?"Accept-Encoding: identity\r\n":"");
  if(n<0 || (size_t)n>=sizeof request)return -1;
  if(time(NULL)<1577836800){fprintf(stderr,"httpsget: set the system clock before TLS\n");return -1;}
  if(read_roots(cafile)<0)return -1;
  br_ssl_client_init_full(&client,&verifier,roots,nr);
  br_ssl_engine_set_versions(&client.eng,BR_TLS12,BR_TLS12);
  static const uint16_t suites[]={
    BR_TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256,
    BR_TLS_ECDHE_RSA_WITH_AES_128_GCM_SHA256,
    BR_TLS_ECDHE_ECDSA_WITH_CHACHA20_POLY1305_SHA256,
    BR_TLS_ECDHE_RSA_WITH_CHACHA20_POLY1305_SHA256,
    BR_TLS_ECDHE_ECDSA_WITH_AES_256_GCM_SHA384,
    BR_TLS_ECDHE_RSA_WITH_AES_256_GCM_SHA384
  };
  br_ssl_engine_set_suites(&client.eng,suites,sizeof suites/sizeof suites[0]);
  br_ssl_engine_set_buffer(&client.eng,iobuf,sizeof iobuf,1);
  if(!br_ssl_client_reset(&client,host,0)){
    fprintf(stderr,"httpsget: TLS initialization failed (%d); secure kernel entropy required; run randomseed -i\n",br_ssl_engine_last_error(&client.eng));return -1;
  }
  signal(SIGPIPE,SIG_IGN);
  fd=netconnect(host,port);if(fd<0)return -1;
  br_sslio_init(&io,&client.eng,tls_read,&fd,tls_write,&fd);
  if(br_sslio_write_all(&io,request,n)<0 || br_sslio_flush(&io)<0){
    fprintf(stderr,"httpsget: TLS request failed (TLS error %d)\n",httpserror());
    httpsclose();return -1;
  }
  return 0;
}

int httpsopen(const char *host,const char *path,const char *port,const char *cafile)
{
  return openrequest(host,path,port,cafile,0);
}

int httpsopenpkg(const char *host,const char *path,const char *port,const char *cafile)
{
  return openrequest(host,path,port,cafile,1);
}

int httpsread(void *buf,size_t len)
{
  int n=br_sslio_read(&io,buf,len);
  if(n<0 && br_ssl_engine_current_state(&client.eng)==BR_SSL_CLOSED &&
     !br_ssl_engine_last_error(&client.eng))return 0;
  return n;
}

void httpsclose(void)
{
  if(fd>=0){close(fd);fd=-1;}
}

int httpserror(void)
{
  return br_ssl_engine_last_error(&client.eng);
}
