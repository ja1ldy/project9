/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "../crypto/https-client.h"
#include <stdio.h>
#include <unistd.h>
#include <errno.h>

int main(int argc,char **argv)
{
  if(argc<2 || argc>5){fprintf(stderr,"usage: httpsget host [path [port [CA-bundle]]]\n");return 2;}
  const char *host=argv[1],*path=argc>2?argv[2]:"/",*port=argc>3?argv[3]:"443",*cafile=argc>4?argv[4]:"/etc/ssl/cert.pem";
  if(httpsopen(host,path,port,cafile)<0)return 1;
  char buf[1024];int n,received=0,status=1;
  while((n=httpsread(buf,sizeof buf))>0){
    int pos=0;
    while(pos<n){
      int r=write(1,buf+pos,n-pos);
      if(r<0 && errno==EINTR)continue;
      if(r<=0){perror("httpsget: stdout");goto done;}
      pos+=r;
    }
    received=1;
  }
  if(n==0 && received)status=0;
done:
  if(status)fprintf(stderr,"httpsget: TLS or transport failure (TLS error %d)\n",httpserror());
  httpsclose();return status;
}
