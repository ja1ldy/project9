/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#define fork testfork
#define wait testwait
#define exit testexit
#define exec testexec
#define printf testprintf
#define getuid testuid
#define statvfs teststatvfs
#define reboot testreboot
#define main testhalt
#include "../usr/bin/halt.c"
#undef main
#define main testrestart
#include "../usr/bin/reboot.c"
#undef main
#undef fork
#undef wait
#undef exit
#undef exec
#undef printf
#undef getuid
#undef statvfs
#undef reboot

extern void abort(void) __attribute__((noreturn));
extern int puts(const char *);
#define CHECK(x) do { if(!(x)){puts("shutdown seed test failed at " #x);abort();} } while(0)
static int uid, query, flags, forks, waits, queries, mode;
int testuid(void){return uid;}
int teststatvfs(const char *path, struct p9_fsstat *s){CHECK(path[0]=='/'&&!path[1]);queries++;s->flags=flags;return query;}
int testfork(void){forks++;return 1;}
int testwait(void){waits++;return 1;}
int testexec(char *path,char **args){(void)path;(void)args;abort();}
int testexit(void){abort();}
void testprintf(int fd,const char *fmt,...){(void)fd;(void)fmt;}
int testreboot(int value){CHECK(value==mode);return -P9_EIO;}

int
main(void)
{
  for(mode=RB_REBOOT;mode<=RB_POWEROFF;mode++){
    int (*command)(int,char **)=mode==RB_REBOOT?testrestart:testhalt;
    for(int i=0;i<5;i++){
      uid=i==4?1000:0;
      query=i==2?-P9_ENOSYS:i==3?-P9_EIO:0;
      flags=i==1?P9_ST_RDONLY:0;
      forks=waits=queries=0;
      CHECK(command(1,0)==1 && queries==!uid);
      CHECK(forks==(i==0||i==2) && waits==forks);
    }
  }
  puts("shutdown seed persistence skips read-only and faulted roots, retains legacy compatibility");
  return 0;
}
