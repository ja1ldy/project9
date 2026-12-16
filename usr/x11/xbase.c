/* SPDX-License-Identifier: ISC */
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <p9display.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>
#include "tinyx.h"
#define CLIENTS 24
#define BUFFER 8192
static volatile sig_atomic_t stopping;
struct queue {unsigned start,end;unsigned char b[BUFFER];};
struct peer {int fd;tinyx_client *client;struct queue rx,tx;};
static struct peer peers[CLIENTS];
static void stop(int s){(void)s;stopping=1;}
static uint32_t milliseconds(void *p){(void)p;struct timespec ts;if(clock_gettime(CLOCK_MONOTONIC,&ts)<0)return 0;return (uint32_t)((uint64_t)ts.tv_sec*1000+ts.tv_nsec/1000000);}
static void log_message(void *p,tinyx_log_level level,const char *s){(void)p;if(level!=TINYX_LOG_AUDIT)fputs(s,stderr);}
static int nonblock(int fd){return fcntl(fd,F_SETFL,O_RDWR|O_NONBLOCK);}
static void drop(struct peer *p){if(p->client)tinyx_client_destroy(p->client);if(p->fd>=0)close(p->fd);memset(p,0,sizeof *p);p->fd=-1;}
static uint32_t *last_pixels;
static size_t last_size;
static int repaint=1;
static int same_pixels(const uint32_t *a,const uint32_t *b,unsigned n){
    /* Compare RAM, never read the uncached hardware framebuffer. */
    size_t q=n/2;unsigned char eq=1;
    if(q)__asm__ volatile("cld; repe cmpsq; sete %0":"=qm"(eq),"+S"(a),"+D"(b),"+c"(q)::"cc","memory");
    return eq&&(!(n&1)||*a==*b);
}
static int present(tinyx_server *s){
 tinyx_damage_rect r[64];size_t n=0;tinyx_status st=tinyx_server_take_damage(s,r,64,&n);
 if(st!=TINYX_OK){fprintf(stderr,"xbase: damage query failed (%d)\n",(int)st);return -1;}
 if(!n&&!repaint)return 0;
 tinyx_framebuffer_info fb;if(tinyx_server_get_framebuffer(s,&fb)!=TINYX_OK||!fb.pixels||fb.stride_bytes%4||fb.stride_bytes/4>P9_FB_RECT_WIDTH||fb.stride_bytes/4<fb.width||!fb.height||fb.height>1536){fputs("xbase: invalid framebuffer geometry\n",stderr);return -1;}
 size_t bytes=(size_t)fb.stride_bytes*fb.height;
 if(last_size!=bytes){free(last_pixels);last_pixels=malloc(bytes);last_size=last_pixels?bytes:0;repaint=1;}
 if(repaint){r[0]=(tinyx_damage_rect){0,0,fb.width,fb.height};n=1;}
 for(size_t i=0;i<n&&i<64;++i){
  int64_t left=r[i].x,top=r[i].y,right=left+r[i].width,bottom=top+r[i].height;
  if(left<0)left=0;if(top<0)top=0;if(right>fb.width)right=fb.width;if(bottom>fb.height)bottom=fb.height;
  if(right<=left||bottom<=top)continue;
  unsigned x=(unsigned)left,y=(unsigned)top,w=(unsigned)(right-left),h=(unsigned)(bottom-top),stride=fb.stride_bytes/4;
  for(unsigned j=0;j<h;){unsigned m=h-j;if(m>P9_FB_RECT_ROWS)m=P9_FB_RECT_ROWS;
   const uint32_t *p=(const uint32_t *)fb.pixels+(y+j)*stride+x;
   uint32_t *old=last_pixels?last_pixels+(y+j)*stride+x:0;
   /* Skip unchanged rows, including redundant full-screen damage. */
   unsigned first=0,end=m;
   if(old&&!repaint){while(first<m&&same_pixels(p+first*stride,old+first*stride,w))++first;while(end>first&&same_pixels(p+(end-1)*stride,old+(end-1)*stride,w))--end;}
   if(end>first){struct p9_fbrect rect={x,y+j+first,w,end-first,stride,0,(uintptr_t)(p+first*stride)};
    if(p9_fb_rect(&rect)<0){fprintf(stderr,"xbase: present x=%u y=%u w=%u h=%u stride=%u errno=%d\n",rect.x,rect.y,rect.width,rect.height,rect.stride,errno);repaint=1;return -1;}
    if(old)for(unsigned k=first;k<end;++k)memcpy(old+k*stride,p+k*stride,w*4u);}
   j+=m;
  }
 }
 repaint=0;return 0;
}
static unsigned keycode(unsigned k){unsigned code=k&255;if(!(k&256)){if(code>=1&&code<=0x53)return code+8;return code==0x57?95:code==0x58?96:0;}static const unsigned char arrows[]={110,111,112,0,113,0,114,0,115,116,117,118,119};if(code>=0x47&&code<=0x53)return arrows[code-0x47];switch(code){case 0x1c:return 104;case 0x1d:return 105;case 0x35:return 106;case 0x38:return 108;default:return 0;}}
static void input(tinyx_server *s){static unsigned buttons;for(unsigned i=0;i<64;++i){struct p9_input e;if(p9_input_poll(&e)<=0)break;if(e.type==P9_INPUT_KEY){unsigned k=keycode(e.code);if(k)tinyx_key(s,k,!!e.value);}else if(e.type==P9_INPUT_POINTER){tinyx_pointer_motion_relative(s,e.dx,e.dy);static const unsigned b[]={1,3,2};for(unsigned j=0;j<3;++j)if((buttons^e.code)&(1u<<j))tinyx_pointer_button(s,b[j],!!(e.code&(1u<<j)));buttons=e.code;}}}
static int drive(tinyx_server *s,int fd,int graphical){for(unsigned i=0;i<CLIENTS;++i)peers[i].fd=-1;int result=0;unsigned failed=0;uint32_t last_present=0;while(!stopping){struct pollfd f[CLIENTS+1];f[0]=(struct pollfd){fd,POLLIN,0};
 for(unsigned i=0;i<CLIENTS;++i){struct peer *p=&peers[i];if(p->fd>=0&&p->rx.start<p->rx.end){size_t n=0;tinyx_status st=tinyx_client_send(p->client,p->rx.b+p->rx.start,p->rx.end-p->rx.start,&n);if(st!=TINYX_OK&&st!=TINYX_ERROR_WOULD_BLOCK)drop(p);else p->rx.start+=n;}}
 if(graphical)input(s);tinyx_step_result step;if(tinyx_server_step(s,32,&step)!=TINYX_OK){fputs("xbase: server step failed\n",stderr);result=1;break;}if(step.generation_finished){fputs("xbase: generation finished\n",stderr);break;}if(graphical&&(repaint||(uint32_t)(milliseconds(0)-last_present)>=16)){last_present=milliseconds(0);if(present(s)<0){repaint=1;if(++failed>=3){fputs("xbase: framebuffer presentation failed repeatedly\n",stderr);result=1;break;}}else failed=0;}
 for(unsigned i=0;i<CLIENTS;++i){struct peer *p=&peers[i];if(p->fd>=0&&p->tx.start==p->tx.end){size_t n=0;tinyx_status st=tinyx_client_receive(p->client,p->tx.b,BUFFER,&n);if(st!=TINYX_OK&&st!=TINYX_ERROR_WOULD_BLOCK)drop(p);else {p->tx.start=0;p->tx.end=n;}}f[i+1]=(struct pollfd){p->fd,(p->rx.start==p->rx.end?POLLIN:0)|(p->tx.start<p->tx.end?POLLOUT:0),0};}
 int r=poll(f,CLIENTS+1,step.immediate_work?0:5);if(r<0){if(errno==EINTR)continue;perror("xbase: poll");result=1;break;}
 for(unsigned i=0;i<CLIENTS;++i){struct peer *p=&peers[i];if(p->fd<0)continue;short ev=f[i+1].revents;if(ev&(POLLERR|POLLNVAL)){drop(p);continue;}if((ev&(POLLIN|POLLHUP))&&p->rx.start==p->rx.end){ssize_t n=read(p->fd,p->rx.b,BUFFER);if(n>0){p->rx.start=0;p->rx.end=n;}else if(!n||(errno!=EAGAIN&&errno!=EINTR)){drop(p);continue;}}if(ev&POLLOUT){ssize_t n=write(p->fd,p->tx.b+p->tx.start,p->tx.end-p->tx.start);if(n>0)p->tx.start+=n;else if(n<0&&errno!=EAGAIN&&errno!=EINTR)drop(p);}}
 if(f[0].revents&POLLIN){int c=accept(fd,0,0);if(c>=0){unsigned i=0;while(i<CLIENTS&&peers[i].fd>=0)++i;if(i==CLIENTS||nonblock(c)<0||tinyx_client_open(s,0,&peers[i].client)!=TINYX_OK)close(c);else peers[i].fd=c;}}}
 for(unsigned i=0;i<CLIENTS;++i)drop(&peers[i]);free(last_pixels);last_pixels=0;last_size=0;repaint=1;return result;}
static int check(tinyx_server *s){tinyx_client *c;unsigned char hello[12]={'l',0,11,0};unsigned char reply[4096];size_t n=0;if(tinyx_client_open(s,0,&c)!=TINYX_OK)return 1;int ok=tinyx_client_send(c,hello,sizeof hello,&n)==TINYX_OK&&n==sizeof hello;for(unsigned i=0;ok&&i<100;++i){tinyx_step_result step;ok=tinyx_server_step(s,128,&step)==TINYX_OK;if(tinyx_client_receive_pending(c)>=8)break;}n=0;if(ok)ok=tinyx_client_receive(c,reply,sizeof reply,&n)==TINYX_OK&&n>=8&&reply[0]==1&&reply[2]==11;tinyx_client_destroy(c);puts(ok?"xbase: X11 setup PASS":"xbase: X11 setup failed");return !ok;}
int main(int argc,char **argv){int test=argc==2&&!strcmp(argv[1],"--check"),headless=argc==3&&!strcmp(argv[1],":0")&&!strcmp(argv[2],"--headless");if(!headless&&(argc>2||(argc==2&&!test&&strcmp(argv[1],":0")))){fputs("usage: xbase [:0 [--headless] | --check]\n",stderr);return 2;}struct p9_fbinfo fb={0};int claim=0,fd=-1,result=1;tinyx_server *s=0;tinyx_screen_config screen;tinyx_screen_config_init(&screen);screen.framebuffer.width=320;screen.framebuffer.height=200;
 if(!test){if(!headless){if(p9_fb_info(&fb)<0||fb.width>2048||fb.height>1536||!fb.width||!fb.height){fputs("xbase: unsupported framebuffer\n",stderr);return 1;}screen.framebuffer.width=fb.width;screen.framebuffer.height=fb.height;}fd=socket(AF_UNIX,SOCK_STREAM,0);struct sockaddr_un a={.sun_family=AF_UNIX,.sun_path="/tmp/.X11-unix/X0"};if(fd<0||bind(fd,(struct sockaddr *)&a,sizeof a)<0||listen(fd,8)<0||nonblock(fd)<0){perror("xbase: local socket");goto out;}if(!headless){if(p9_fb_claim()<0){perror("xbase: display");goto out;}claim=1;}}
 signal(SIGTERM,stop);signal(SIGINT,stop);signal(SIGHUP,stop);signal(SIGPIPE,SIG_IGN);tinyx_config config;tinyx_config_init(&config);config.initial_screen=&screen;config.host.monotonic_time_ms=milliseconds;config.host.log=log_message;tinyx_error error;
 if(tinyx_server_create(&config,&s,&error)!=TINYX_OK){fprintf(stderr,"xbase: %s\n",error.message);goto out;}if(!test){struct sigaction old;if(sigaction(SIGUSR1,0,&old)==0&&old.sa_handler==SIG_IGN)kill(getppid(),SIGUSR1);}
 result=test?check(s):drive(s,fd,!headless);
 out:if(s)tinyx_server_destroy(s);if(fd>=0)close(fd);if(claim)p9_fb_release();return result;}
