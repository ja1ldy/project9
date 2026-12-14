/* SPDX-License-Identifier: ISC */
#include "sh.h"
/* temporary shell until the native pksh port */
/* one pipeline with whitespace separated operators until pksh is native */
struct command {char *argv[17];const char *input,*output;unsigned argc,append;};
static long ptr(const void *p){return (long)(uintptr_t)p;}
static int output_device(const char *s){return equal9(s,"/dev/null")||equal9(s,"/dev/tty")||equal9(s,"/dev/console");}
static void child_exit(int status){p9_call(P9_SYS_EXIT,status,0,0);for(;;){} }
static void execute_child(struct command *cmd,char **env,int *pipefd,unsigned side) {
    if(pipefd){if(p9_call(P9_SYS_DUP2,pipefd[side?0:1],side?0:1,0)<0)child_exit(126);p9_call(P9_SYS_CLOSE,pipefd[0],0,0);p9_call(P9_SYS_CLOSE,pipefd[1],0,0);}
    for(unsigned i=0;i<2;++i){const char *path=i?cmd->output:cmd->input;if(!path)continue;
        unsigned flags=i?(1|(cmd->append?P9_O_APPEND:0)):0;
        if(i && !output_device(path) && p9_call(P9_SYS_ALLOC_ENABLED,0,0,0)==1)flags|=P9_O_CREAT|(cmd->append?0:P9_O_TRUNC);
        long fd=p9_call(P9_SYS_OPEN,ptr(path),flags,0644);if(fd<0){const char *msg="redirection: cannot open\n";p9_call(P9_SYS_WRITE,2,ptr(msg),strlen9(msg));child_exit(126);}
        if(fd!=(long)i){if(p9_call(P9_SYS_DUP2,fd,i,0)<0)child_exit(126);p9_call(P9_SYS_CLOSE,fd,0,0);}
    }
    char path[256];unsigned slash=0;for(unsigned i=0;cmd->argv[0][i];++i)if(cmd->argv[0][i]=='/')slash=1;
    for(unsigned j=0;j<(slash?1u:2u);++j){unsigned n=0;const char *prefix=slash?"":j?"/sbin/":"/bin/";while(*prefix)path[n++]=*prefix++;
        for(unsigned i=0;cmd->argv[0][i];++i)path[n++]=cmd->argv[0][i];
        path[n]=0;
        p9_call(P9_SYS_EXECVE,ptr(path),ptr(cmd->argv),ptr(env));
    }
    child_exit(127);
}
/* returns -1 for ordinary commands, otherwise consumes the command line */
static int compound(int argc,char **argv,char **env) {
    struct command cmd[2]={0};unsigned side=0,special=0;
    for(int i=0;i<argc;++i){char *a=argv[i];
        if(equal9(a,"|")){special=1;if(side || !cmd[0].argc)goto syntax;side=1;continue;}
        if(equal9(a,"<")||equal9(a,">")||equal9(a,">>")){special=1;unsigned out=a[0]=='>';if(++i==argc || equal9(argv[i],"|") || equal9(argv[i],"<") || equal9(argv[i],">") || equal9(argv[i],">>"))goto syntax;
            const char **target=out?&cmd[side].output:&cmd[side].input;
            if(*target)goto syntax;
            if(out && !equal9(a,">>") && !output_device(argv[i]) && p9_call(P9_SYS_ALLOC_ENABLED,0,0,0)!=1){puts9("redirection: regular file truncation not supported\n");return 1;}
            *target=argv[i];if(out)cmd[side].append=equal9(a,">>") && !output_device(argv[i]);continue;
        }
        cmd[side].argv[cmd[side].argc++]=a;
    }
    if(!special)return -1;
    if(!cmd[0].argc || !cmd[side].argc || (side && (cmd[0].output || cmd[1].input)))goto syntax;
    for(unsigned i=0;i<=side;++i)if(equal9(cmd[i].argv[0],"cd"))goto syntax;
    int f[2]={-1,-1},status=0;long pid[2]={-1,-1};
    if(side && p9_call(P9_SYS_PIPE,ptr(f),0,0)<0){puts9("pipe: failed\n");return 1;}
    for(unsigned i=0;i<=side;++i){pid[i]=p9_call(P9_SYS_FORK,0,0,0);if(!pid[i])execute_child(&cmd[i],env,side?f:0,i);if(pid[i]<0)break;}
    if(side){p9_call(P9_SYS_CLOSE,f[0],0,0);p9_call(P9_SYS_CLOSE,f[1],0,0);}
    if(pid[side]<0 && pid[0]>0)p9_call(P9_SYS_KILL,pid[0],15,0);
    for(unsigned i=0;i<=side;++i)if(pid[i]>0){if(p9_call(P9_SYS_WAITPID,pid[i],ptr(&status),0)<0)status=1<<8;}
    if(pid[side]<0){puts9("fork: failed\n");return 1;}
    if(status){puts9("status ");number9((unsigned)status&255?128+((unsigned)status&255):((unsigned)status>>8)&255);puts9("\n");}
    return 0;
 syntax:
    puts9("syntax error\n");return 1;
}
int shell_main(void) {
    char line[128],history[128]={0},*argv[17];
    char *env[]={"PATH=/bin:/sbin","HOME=/root","TERM=vt100",0};
    puts9("\n\nProject9/amd64 0.11d.1\n");
    for(;;) {
        puts9("# ");size_t n=0,cursor=0;int overflow=0;unsigned esc=0;
        for(;;) {
            char c;long r=p9_read(&c,1);
            if(r!=1) return r==0?0:1;
            if(c==27) {esc=1;continue;}
            if(esc==1) {esc=c=='['?2:0;continue;}
            if(esc==2) {esc=0;
                if(c=='D' && cursor) {--cursor;puts9("\b");}
                else if(c=='C' && cursor<n) {p9_write(line+cursor,1);++cursor;}
                else if(c=='H') {while(cursor) {--cursor;puts9("\b");}}
                else if(c=='F') {p9_write(line+cursor,n-cursor);cursor=n;}
                else if(c=='A' || c=='B') {while(cursor) {--cursor;puts9("\b");}for(size_t i=0;i<n;++i)puts9(" ");for(size_t i=0;i<n;++i)puts9("\b");n=0;if(c=='A')while(history[n]) {line[n]=history[n];++n;}p9_write(line,n);cursor=n;overflow=0;}
                continue;
            }
            if(c==1) {while(cursor) {--cursor;puts9("\b");}continue;}
            if(c==5) {p9_write(line+cursor,n-cursor);cursor=n;continue;}
            if(c=='\n') {puts9("\n");break;}
            if(c==3) {puts9("^C\n");n=0;overflow=0;break;}
            if(c==4 && !n) {puts9("\n");return 0;}
            if(c==8 || c==127) {if(cursor) {--cursor;--n;for(size_t i=cursor;i<n;++i)line[i]=line[i+1];puts9("\b");p9_write(line+cursor,n-cursor);puts9(" ");for(size_t i=cursor;i<=n;++i)puts9("\b");}continue;}
            if(c>=32 && c<127) {if(n<sizeof(line)-1 && !overflow) {for(size_t i=n;i>cursor;--i)line[i]=line[i-1];line[cursor]=c;++n;p9_write(line+cursor,n-cursor);++cursor;for(size_t i=cursor;i<n;++i)puts9("\b");} else overflow=1;}
        }
        if(overflow) {puts9("line too long\n");continue;}
        line[n]=0;if(n)for(size_t i=0;i<=n;++i)history[i]=line[i];int argc=split9(line,argv,16);
        if(argc<0) {puts9("too many arguments\n");continue;}
        if(!argc) continue;
        argv[argc]=0;
        if(compound(argc,argv,env)>=0)continue;
        if(equal9(argv[0],"cd")) {if(argc>2 || p9_call(P9_SYS_CHDIR,(long)(uintptr_t)(argc==2?argv[1]:"/root"),0,0)<0) puts9("cd: cannot change directory\n");continue;}
        char path[256];unsigned pos=0,slash=0;
        for(unsigned i=0;argv[0][i];++i) if(argv[0][i]=='/') slash=1;
        if(!slash) {const char *s="/bin/";while(*s)path[pos++]=*s++;}
        for(unsigned i=0;argv[0][i];++i) path[pos++]=argv[0][i];
        path[pos]=0;
        long result=p9_call(P9_SYS_RUN,(long)(uintptr_t)path,(long)(uintptr_t)argv,(long)(uintptr_t)env);
        if(result<0 && !slash){const char *s="/sbin/";pos=0;while(*s)path[pos++]=*s++;for(unsigned i=0;argv[0][i];++i)path[pos++]=argv[0][i];path[pos]=0;result=p9_call(P9_SYS_RUN,(long)(uintptr_t)path,(long)(uintptr_t)argv,(long)(uintptr_t)env);}
        if(result<0) {puts9(argv[0]);puts9(": cannot execute\n");}
        else if(result) {puts9("status ");number9((uint64_t)result);puts9("\n");}
    }
}
