/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#define main init_main
#define readlink mock_readlink
#define unlink mock_unlink
#define chmod mock_chmod
#define mkdir mock_mkdir
#define printf mock_printf
#include "../usr/init/init.c"
#undef main
extern void abort(void) __attribute__((noreturn));
extern int puts(const char *);
#define CHECK(x) do { if(!(x)) abort(); } while(0)
static int scenario, removed, changed, created;
int statx(const char *path,struct statx *info)
{
  memset(info,0,sizeof *info);
  if(!strcmp(path,"/tmp")){
    info->st.type=T_DIR;
    info->mode=scenario==10?0777:01777;
    info->uid=scenario==11?1000:0;
    return 0;
  }
  if(!strcmp(path,"/tmp/.X11-unix")){
    info->st.type=T_DIR;
    info->mode=scenario==4?0777:(scenario==12 || scenario==13)?0755:01777;
    info->uid=scenario==5?1:0;
    return (scenario==6 || (scenario==13 && !created))?-1:0;
  }
  CHECK(!strcmp(path,"/tmp/.X11-unix/X0"));
  info->st.type=scenario==2?T_FILE:T_SOCKET;
  return scenario==1?-1:0;
}
int mock_readlink(const char *path,char *buf,int n)
{
  (void)buf; (void)n;
  return (scenario==3 && !strcmp(path,"/tmp/.X11-unix/X0")) ||
         (scenario==7 && !strcmp(path,"/tmp/.X11-unix")) ||
         (scenario==8 && !strcmp(path,"/tmp")) ? 1:-1;
}
int mock_mkdir(const char *path)
{
  CHECK(!strcmp(path,"/tmp/.X11-unix"));
  created++;
  return scenario==13?0:-1;
}
int mock_chmod(const char *path,int mode)
{
  CHECK(!strcmp(path,"/tmp/.X11-unix") && mode==01777);
  changed++;
  return 0;
}
int mock_unlink(const char *path)
{
  CHECK(!strcmp(path,"/tmp/.X11-unix/X0"));
  removed++;
  return scenario==9?-1:0;
}
void mock_printf(int fd,const char *fmt,...){ (void)fd; (void)fmt; }
int main(void)
{
  for(scenario=0;scenario<14;scenario++){
    removed=changed=created=0;
    clear_x11_socket();
    CHECK(removed==(scenario==0||scenario==9||scenario==12||scenario==13));
    CHECK(changed==(scenario==12||scenario==13));
    CHECK(created==(scenario==6||scenario==13));
  }
  puts("x11 boot socket cleanup safety tests passed");
  return 0;
}
