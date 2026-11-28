/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <netdb.h>
#include <arpa/inet.h>
#include <poll.h>
#define CHECK(x) do { if(!(x)){fprintf(stderr,"netcheck: %s failed\n",#x);return 1;} } while(0)
int main(void)
{
  int a=socket(AF_INET,SOCK_DGRAM,0),b=socket(AF_INET,SOCK_DGRAM,0);
  CHECK(a>=0 && b>=0);
  struct sockaddr_in local={.sin_family=AF_INET,.sin_port=htons(41234),.sin_addr={htonl(INADDR_LOOPBACK)}};
  CHECK(bind(a,(struct sockaddr*)&local,sizeof local)==0);
  CHECK(connect(b,(struct sockaddr*)&local,sizeof local)==0);
  CHECK(send(b,"hello",5,0)==5);
  struct pollfd p={a,POLLIN,0};CHECK(poll(&p,1,1000)==1 && (p.revents&POLLIN));
  char buf[16];struct sockaddr_in peer;socklen_t n=sizeof peer;
  CHECK(recvfrom(a,buf,sizeof buf,0,(struct sockaddr*)&peer,&n)==5 && n==sizeof peer && !memcmp(buf,"hello",5));
  CHECK(peer.sin_addr.s_addr==htonl(INADDR_LOOPBACK) && peer.sin_port);
  CHECK(sendto(a,"world",5,0,(struct sockaddr*)&peer,n)==5);
  p=(struct pollfd){b,POLLIN,0};CHECK(poll(&p,1,1000)==1 && (p.revents&POLLIN));
  CHECK(read(b,buf,sizeof buf)==5 && !memcmp(buf,"world",5));
  CHECK(recv(b,buf,sizeof buf,MSG_DONTWAIT)==-1 && errno==EAGAIN);
  close(a);close(b);
  struct addrinfo hints={.ai_family=AF_INET,.ai_socktype=SOCK_DGRAM},*ai=0;
  CHECK(!getaddrinfo("localhost","53",&hints,&ai) && ai && ai->ai_addrlen==sizeof local);
  CHECK(((struct sockaddr_in*)ai->ai_addr)->sin_addr.s_addr==htonl(INADDR_LOOPBACK));
  freeaddrinfo(ai);
  puts("netcheck: UDP loopback and resolver ABI passed");return 0;
}
