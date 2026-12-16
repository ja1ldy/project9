/* SPDX-License-Identifier: ISC */
#include "../../../user/sh.h"
#include "../../../user/rc.h"
static long open9(const char *path) {return p9_call(P9_SYS_OPEN,(long)(uintptr_t)path,0,0);}
static void long_entry(const struct p9_stat *st){
    char mode[11];mode[0]=(st->mode&0170000)==0040000?'d':(st->mode&0170000)==0020000?'c':'-';
    for(unsigned i=0;i<9;++i)mode[i+1]=(st->mode&(1u<<(8-i)))?"rwx"[i%3]:'-';
    mode[10]=0;puts9(mode);puts9(" ");number9(st->size);puts9(" ");
}
static int filecmd(const char *path,int list) {
    long fd=open9(path);if(fd<0) {puts9("cannot open ");puts9(path);puts9("\n");return 1;}
    long r;struct p9_stat st;
    if(p9_call(P9_SYS_FSTAT,fd,(long)(uintptr_t)&st,0)<0) r=-1;
    else if(list && ((list&8)||(st.mode&0170000)!=0040000)) {if(list&4)long_entry(&st);puts9(path);puts9("\n");r=0;}
    else if(list) {struct p9_dirent d;while((r=p9_call(P9_SYS_READDIR,fd,(long)(uintptr_t)&d,0))>0) {if(!(list&2) && d.name[0]=='.') continue;
        if(list&4){char full[256];size_t a=strlen9(path),b=strlen9(d.name);struct p9_stat item;
            if(a+b+2>sizeof(full)){r=-1;break;}for(size_t i=0;i<a;++i)full[i]=path[i];full[a++]='/';for(size_t i=0;i<=b;++i)full[a+i]=d.name[i];
            if(p9_call(P9_SYS_STAT,(long)(uintptr_t)full,(long)(uintptr_t)&item,0)<0)puts9("?????????? ? ");else long_entry(&item);
        }puts9(d.name);puts9("\n");}}
    else {char b[512];while((r=p9_call(P9_SYS_READ,fd,(long)(uintptr_t)b,sizeof(b)))>0) if(p9_write(b,(size_t)r)!=r) {r=-1;break;}}
    p9_call(P9_SYS_CLOSE,fd,0,0);if(r<0) puts9("read failed\n");return r<0;
}
static int parse_num(const char *s,unsigned base,uint64_t *n){*n=0;if(!*s)return 0;while(*s){unsigned d=(unsigned)(*s++-'0');if(d>=base || *n>(UINT64_MAX-d)/base)return 0;*n=*n*base+d;}return 1;}
static long ptr9(const void *p){return (long)(uintptr_t)p;}
int shell_main(int argc,char **argv,char **envp) {
    const char *cmd=P9_COMMAND;
    if(equal9(cmd,"stat")){if(argc<2)return 1;int e=0;for(int i=1;i<argc;++i){struct p9_stat st;if(p9_call(P9_SYS_STAT,ptr9(argv[i]),ptr9(&st),0)<0){puts9("stat: cannot stat ");puts9(argv[i]);puts9("\n");e=1;continue;}puts9(argv[i]);puts9(": size ");number9(st.size);puts9(" inode ");number9(st.ino);puts9(" mode ");for(int shift=15;shift>=0;shift-=3){char c=(char)('0'+((st.mode>>shift)&7));p9_write(&c,1);}puts9("\n");}return e;}
    if(equal9(cmd,"ls")) {int e=0,list=1,i=1;while(i<argc && argv[i][0]=='-' && argv[i][1]){if(equal9(argv[i],"--")){++i;break;}for(const char *p=argv[i]+1;*p;++p){if(*p=='a')list|=2;else if(*p=='l')list|=4;else if(*p=='d')list|=8;else return 1;}++i;}if(i==argc)return filecmd(".",list);for(;i<argc;++i)e|=filecmd(argv[i],list);return e;}
    if(equal9(cmd,"cat")) {int e=0;for(int i=argc==1?0:1;i<argc;++i) {if(i && !equal9(argv[i],"-"))e|=filecmd(argv[i],0);else {char b[512];long n;int tty=p9_call(P9_SYS_ISATTY,0,0,0)==1;while((n=p9_read(b,sizeof(b)))>0) {if(tty && b[0]==4)break;if(p9_write(b,n)!=n)return 1;}if(n<0)e=1;}}return e;}
    if(equal9(cmd,"pwd")) {char b[256];if(p9_call(P9_SYS_GETCWD,(long)(uintptr_t)b,sizeof(b),0)<0)return 1;puts9(b);puts9("\n");return 0;}
    if(equal9(cmd,"uname")) {puts9(argc>1 && equal9(argv[1],"-m")?"amd64\n":argc>1 && equal9(argv[1],"-r")?"0.14c\n":argc>1 && equal9(argv[1],"-a")?"Project9 0.14c amd64\n":"Project9\n");return 0;}
    if(equal9(cmd,"echo")) {int first=argc>1&&equal9(argv[1],"-n")?2:1;for(int i=first;i<argc;++i) {if(i>first && p9_write(" ",1)!=1)return 1;size_t n=strlen9(argv[i]);if(p9_write(argv[i],n)!=(long)n)return 1;}return first==1&&p9_write("\n",1)!=1;}
    if(equal9(cmd,"env")) {for(;*envp;++envp) {puts9(*envp);puts9("\n");}return 0;}
    if(equal9(cmd,"uptime")) {number9((uint64_t)p9_call(P9_SYS_UPTIME,0,0,0)/1000000000);puts9(" seconds\n");return 0;}
    if(equal9(cmd,"free")) {struct p9_meminfo m;if(p9_call(P9_SYS_MEMINFO,(long)(uintptr_t)&m,0,0)<0)return 1;number9(m.available/1024);puts9(" KiB available / ");number9(m.total/1024);puts9(" KiB managed\n");return 0;}
    if(equal9(cmd,"pid")) {number9((uint64_t)p9_call(P9_SYS_GETPID,0,0,0));puts9("\n");return 0;}
    if(equal9(cmd,"bootmode")) {long m=p9_call(P9_SYS_BOOTMODE,0,0,0);puts9(m==2?"ramdisk\n":m?"single-user\n":"normal\n");return 0;}
    if(equal9(cmd,"clear")) {puts9("\033[2J\033[H");return 0;}
    if(equal9(cmd,"ps")) {struct p9_procinfo a[P9_PROC_MAX];long n=p9_call(P9_SYS_PS,(long)(uintptr_t)a,P9_PROC_MAX,0);if(n<0)return 1;puts9("pid ppid state\n");for(long i=0;i<n;++i){number9(a[i].pid);puts9(" ");number9(a[i].ppid);puts9(" ");number9(a[i].state);puts9("\n");}return 0;}
    if(equal9(cmd,"kill")) {if(argc!=2 && argc!=3)return 1;unsigned sig=15;if(argc==3){if(equal9(argv[1],"-9"))sig=9;else if(equal9(argv[1],"-0"))sig=0;else if(!equal9(argv[1],"-15"))return 1;}const char *s=argv[argc-1];unsigned pid=0;if(!*s)return 1;while(*s){if(*s<'0'||*s>'9'||pid>100000000)return 1;pid=pid*10+(unsigned)(*s++-'0');}return p9_call(P9_SYS_KILL,pid,sig,0)<0;}
    if(equal9(cmd,"rcctl")){if(argc!=3){puts9("usage: rcctl start|stop|restart|status service\n");return 2;}return rc_run(argv[1],argv[2])!=0;}
    if(equal9(cmd,"shutdown")){if(argc!=3 || !equal9(argv[2],"now") || (!equal9(argv[1],"-p") && !equal9(argv[1],"-r"))){puts9("usage: shutdown -p|-r now\n");return 1;}if(rc_installed()&&rc_run("stop",0)!=0){puts9("rc: shutdown failed; power operation cancelled\n");return 1;}long r=p9_call(P9_SYS_POWER,equal9(argv[1],"-p")?1:2,0,0);if(r<0)puts9("power operation unavailable\n");return r<0;}
    if(equal9(cmd,"halt")||equal9(cmd,"poweroff")||equal9(cmd,"reboot")){if(rc_installed()&&rc_run("stop",0)!=0){puts9("rc: shutdown failed; power operation cancelled\n");return 1;}long r=p9_call(P9_SYS_POWER,equal9(cmd,"halt")?0:equal9(cmd,"poweroff")?1:2,0,0);if(r<0)puts9("power operation unavailable\n");return r<0;}
    if(equal9(cmd,"sync")){if(p9_call(P9_SYS_SYNC,0,0,0)<0){puts9("sync: failed\n");return 1;}return 0;}
    if(equal9(cmd,"df")){struct p9_fsinfo a;if(p9_call(P9_SYS_FSINFO,ptr9(&a),0,0)<0){puts9("df: ffs audit failed or unsupported\n");return 1;}puts9(a.format==3?"ufs2 free blocks ":"ufs1 free blocks ");number9(a.free_blocks);puts9(" fragments ");number9(a.free_frags);puts9(" inodes ");number9(a.free_inodes);puts9("\n");return 0;}
    if(equal9(cmd,"chmod")){uint64_t m;if(argc!=3 || !parse_num(argv[1],8,&m) || m>0777){puts9("usage: chmod mode file\n");return 1;}if(p9_call(P9_SYS_CHMOD,ptr9(argv[2]),m,0)<0){puts9("chmod: metadata operation rejected\n");return 1;}return 0;}
    if(equal9(cmd,"mv")){if(argc!=3){puts9("usage: mv source destination\n");return 1;}if(p9_call(P9_SYS_RENAME,ptr9(argv[1]),ptr9(argv[2]),0)<0){puts9("mv: rename rejected\n");return 1;}return 0;}
    if(equal9(cmd,"truncate")){uint64_t n;if(argc!=4 || !equal9(argv[1],"-s") || !parse_num(argv[2],10,&n) || n>INT64_MAX){puts9("usage: truncate -s size file\n");return 1;}long fd=p9_call(P9_SYS_OPEN,ptr9(argv[3]),1,0);if(fd<0){puts9("truncate: cannot open\n");return 1;}long r=p9_call(P9_SYS_FTRUNCATE,fd,n,0);p9_call(P9_SYS_CLOSE,fd,0,0);if(r<0)puts9("truncate: resize rejected\n");return r<0;}
    if(equal9(cmd,"mkdir") || equal9(cmd,"rmdir") || equal9(cmd,"rm")){
        if(argc<2){puts9("missing operand\n");return 1;}int e=0;long op=equal9(cmd,"mkdir")?P9_SYS_MKDIR:equal9(cmd,"rmdir")?P9_SYS_RMDIR:P9_SYS_UNLINK;
        for(int i=1;i<argc;++i)if(p9_call(op,ptr9(argv[i]),0755,0)<0){puts9(cmd);puts9(": rejected: ");puts9(argv[i]);puts9("\n");e=1;}
        return e;
    }
    if(equal9(cmd,"touch")){
        if(argc<2)return 1;
        int e=0;for(int i=1;i<argc;++i){long fd=p9_call(P9_SYS_OPEN,ptr9(argv[i]),1|P9_O_CREAT|P9_O_EXCL,0644);if(fd<0){puts9("touch: creation failed (timestamp updates unsupported)\n");e=1;}else p9_call(P9_SYS_CLOSE,fd,0,0);}return e;
    }
    if(equal9(cmd,"cp")){
        if(argc!=3){puts9("usage: cp source new-file\n");return 1;}long in=open9(argv[1]);struct p9_stat st;char b[512];int e=0;
        if(in<0)return 1;
        if(p9_call(P9_SYS_FSTAT,in,ptr9(&st),0)<0 || (st.mode&0170000)!=0100000 ){p9_call(P9_SYS_CLOSE,in,0,0);puts9("cp: only regular files supported\n");return 1;}
        long out=p9_call(P9_SYS_OPEN,ptr9(argv[2]),1|P9_O_CREAT|P9_O_EXCL,0644);if(out<0){p9_call(P9_SYS_CLOSE,in,0,0);puts9("cp: destination creation failed\n");return 1;}
        long r;while((r=p9_call(P9_SYS_READ,in,ptr9(b),sizeof(b)))>0){long pos=0;while(pos<r){long n=p9_call(P9_SYS_WRITE,out,ptr9(b+pos),r-pos);if(n<=0){e=1;break;}pos+=n;}if(e)break;}if(r<0)e=1;
        if(p9_call(P9_SYS_FSYNC,out,0,0)<0)e=1;
        p9_call(P9_SYS_CLOSE,in,0,0);p9_call(P9_SYS_CLOSE,out,0,0);if(e){p9_call(P9_SYS_UNLINK,ptr9(argv[2]),0,0);puts9("cp: copy failed\n");}return e;
    }
    if(equal9(cmd,"true"))return 0;
    if(equal9(cmd,"false"))return 1;
    return 1;
}
