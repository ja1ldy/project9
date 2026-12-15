/* SPDX-License-Identifier: ISC */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <pwd.h>
#include <grp.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/resource.h>
#include <sys/time.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/uio.h>
#include <sys/wait.h>
#include <poll.h>
#define CHECK(x) do{if(!(x)){puts("applicationguest: failed: " #x);return 1;}}while(0)
int shell_main(void){
    char b[64];struct stat st;CHECK(getuid()==0&&getgid()==0&&setuid(1)<0&&errno==EPERM);
    struct passwd *pw=getpwnam("root");CHECK(pw&&pw->pw_uid==0&&!strcmp(pw->pw_dir,"/root"));struct group *g=getgrgid(0);CHECK(g&&!strcmp(g->gr_name,"wheel"));
    struct passwd record,*found;char pwspace[128];
    CHECK(getpwuid_r(0,&record,pwspace,sizeof(pwspace),&found)==0&&found==&record&&!strcmp(record.pw_name,"root"));
    CHECK(getpwnam_r("root",&record,pwspace,1,&found)==ERANGE&&!found);
    CHECK(getpwnam_r("p9-no-such-user",&record,pwspace,sizeof(pwspace),&found)==0&&!found);
    CHECK(gethostname(b,sizeof(b))==0&&!strcmp(b,"project9")&&sysconf(_SC_OPEN_MAX)==32);
    CHECK(lstat("/hello-link",&st)==0&&S_ISLNK(st.st_mode));CHECK(readlink("/hello-link",b,sizeof(b))==5&&!memcmp(b,"hello",5));CHECK(stat("/hello-link",&st)==0&&S_ISREG(st.st_mode)&&st.st_size==6&&st.st_nlink>0);
    FILE *f=fopen("/hello-link","r");CHECK(f&&fgetc(f)=='h'&&ungetc('h',f)=='h'&&ftell(f)==0&&fgets(b,sizeof(b),f)&&!strcmp(b,"hello\n"));CHECK(fgetc(f)==EOF&&feof(f)&&!ferror(f));rewind(f);CHECK(!feof(f)&&fread(b,1,5,f)==5&&!memcmp(b,"hello",5)&&fclose(f)==0);
    int a=open("/hello",O_RDONLY),c=open("/hello",O_RDONLY);CHECK(a>=0&&c>=0&&flock(a,LOCK_EX|LOCK_NB)==0&&flock(c,LOCK_SH|LOCK_NB)<0&&errno==EAGAIN);CHECK(close(a)==0&&flock(c,LOCK_SH|LOCK_NB)==0&&close(c)==0);
    struct timeval tv;CHECK(gettimeofday(&tv,0)==0&&tv.tv_sec>1577836800);time_t t=1709164800;struct tm *tm=gmtime(&t);CHECK(tm&&strftime(b,sizeof(b),"%F",tm)==10&&!strcmp(b,"2024-02-29"));
    struct rlimit lim;struct rusage ru;CHECK(getrlimit(RLIMIT_NOFILE,&lim)==0&&lim.rlim_cur==32&&getrusage(RUSAGE_SELF,&ru)==0);lim.rlim_cur=1;CHECK(setrlimit(RLIMIT_NOFILE,&lim)<0&&errno==ENOTSUP);
    mode_t old=umask(027);CHECK(umask(old)==027);
    int s=socket(AF_UNIX,SOCK_STREAM,0);struct sockaddr_un addr={AF_UNIX,"/tmp/.X11-unix/X0"};CHECK(s>=0&&bind(s,(struct sockaddr *)&addr,sizeof(addr))==0&&listen(s,8)==0);
    pid_t p=fork();CHECK(p>=0);if(!p){close(s);int fd=socket(AF_UNIX,SOCK_STREAM,0);char x[]="AB",y[]="CD";struct iovec v[2]={{x,2},{y,2}};if(fd<0||connect(fd,(struct sockaddr *)&addr,sizeof(addr))<0||writev(fd,v,2)!=4)_exit(2);char z[4];if(read(fd,z,2)!=2||memcmp(z,"ok",2))_exit(3);close(fd);_exit(0);}
    struct pollfd pf={s,POLLIN,0};CHECK(poll(&pf,1,3000)==1);int fd=accept(s,0,0);CHECK(fd>=0);char x[2],y[2];struct iovec v[2]={{x,2},{y,2}};CHECK(readv(fd,v,2)==4&&!memcmp(x,"AB",2)&&!memcmp(y,"CD",2));CHECK(write(fd,"ok",2)==2);int status;CHECK(waitpid(p,&status,0)==p&&status==0&&close(fd)==0&&close(s)==0);
    puts("applicationguest: accounts stat links streams RTC locks resource and X transport PASS");return 0;
}
