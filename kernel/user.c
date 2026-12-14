/* SPDX-License-Identifier: ISC */
#include "p9.h"
#include "user.h"
#include "syscall.h"
#include "storage.h"
#include "devfs.h"
#include "fb.h"
#include "input.h"
#include "ttyline.h"
#define NX (UINT64_C(1)<<63)
#define PTE_U 4u
#define PTE_P 1u
#define PTE_W 2u
static uint64_t user_tables[3][512] __attribute__((aligned(4096)));
static unsigned char syscall_stack[12288] __attribute__((aligned(4096)));
static uint64_t *owned, *leaves;
static uint64_t leaf_phys[USER_PT_COUNT];
static uint64_t current_brk;
static unsigned nowned,active,exited,status,fault_vector,termination_signal;
extern const uint8_t user_elf_start[],user_elf_end[],shell_elf_start[],shell_elf_end[];
static struct pmm *current_pmm;
static unsigned current_pid,boot_mode;
#define FD_MAX 8u
#define PIPE_MAX 4u
#define PIPE_BASE (FD_MAX+4u)
#define DEV_BASE (PIPE_BASE+2u*PIPE_MAX)
#define DEV_NULL DEV_BASE
#define DEV_ZERO (DEV_BASE+3u)
#define DEV_TTY (DEV_BASE+6u)
#define SOCK_BASE (DEV_BASE+9u)
#define SOCK_MAX 12u
#define SOCK_QUEUE 4u
#define SOCK_CAP 1024u
enum { SOCK_FREE,SOCK_IDLE,SOCK_BOUND,SOCK_LISTEN,SOCK_CONNECTED };
struct local_socket {unsigned state,peer,head,count,nonblock,backlog,npending,tty_role,pending[SOCK_QUEUE];struct ttyline tty;char path[108];uint8_t data[SOCK_CAP];};
static struct local_socket *sockets;
static struct ttyline console_tty;
static int console_pending=-1;
static int is_socket(unsigned id){return id>=SOCK_BASE && id<SOCK_BASE+SOCK_MAX;}
static unsigned dev_kind(unsigned id){return id>=DEV_BASE && id<SOCK_BASE?DEV_BASE+((id-DEV_BASE)/3)*3:0;}
static unsigned dev_mode(unsigned id){return (id-DEV_BASE)%3;}
#define DESC_MAX 16u
struct openfile {struct fsnode node;uint64_t offset;unsigned devdir,access,append,tmp;};
static struct openfile files[FD_MAX];
static unsigned char desc[DESC_MAX];
static unsigned next_pid,ppid,current_slot,scheduling;
static struct pipebuf {unsigned head,count;uint8_t data[512];} pipes[PIPE_MAX];
static char cwd[256]="/";
static void close_files(void) {for(unsigned i=0;i<DESC_MAX;++i) desc[i]=0;}
static void init_files(void) {close_files();desc[0]=1;desc[1]=2;desc[2]=3;}
static unsigned descriptor(uint64_t fd) {return fd<DESC_MAX?desc[fd]:0;}
static int busy(unsigned id);
static unsigned slot(void) {unsigned i=0;while(i<DESC_MAX && desc[i]) ++i;return i;}
static int path_join(const char *path,char *out) {
    unsigned n=0;if(!*path) return 0;
    if(*path!='/') {while(cwd[n]) {out[n]=cwd[n];++n;}}
    else out[n++]='/';
    if(n>1 && out[n-1]=='/') --n;
    while(*path) {
        while(*path=='/') ++path;
        if(!*path) break;
        const char *start=path;unsigned len=0;while(*path && *path!='/') {++len;++path;}
        if(len==1 && start[0]=='.') continue;
        if(len==2 && start[0]=='.' && start[1]=='.') {while(n>1 && out[n-1]!='/') --n;if(n>1) --n;continue;}
        if(n+(n>1)+len>=256) return 0;
        if(n>1) out[n++]='/';
        for(unsigned i=0;i<len;++i) out[n++]=start[i];
        if(*path) {struct fsnode node;out[n]=0;if(!fs_lookup(&rootfs,out,&node) || (node.mode&FS_TYPE)!=FS_DIR) return 0;}
    }
    out[n]=0;return 1;
}

extern void user_enter(uint64_t,uint64_t,uint64_t,uint64_t);
static void clear_tables(void) {
    for(unsigned i=0;i<3;++i) for(unsigned j=0;j<512;++j) user_tables[i][j]=0;
    for(unsigned i=0;i<USER_VPAGES;++i)leaves[i]=0;
}
static int load_page(struct pmm *p,uint64_t va,const uint8_t *src,size_t n,unsigned flags) {
    unsigned slot=(unsigned)((va-USER_BASE)/PAGE_SIZE);
    if(slot>=USER_VPAGES || n>PAGE_SIZE || nowned>=USER_PAGE_MAX || leaves[slot]) return 0;
    uint64_t pa=pmm_alloc(p,0,UINT64_MAX);if(!pa) return 0;
    if(!vm_map(VM_BASE,pa,VM_WRITE)) {pmm_free(p,pa);return 0;}
    volatile uint8_t *dst=(volatile uint8_t *)(uintptr_t)VM_BASE;
    for(size_t i=0;i<PAGE_SIZE;++i) dst[i]=i<n?src[i]:0;
    if(!vm_unmap(VM_BASE)) halt();
    owned[nowned++]=pa;
    leaves[slot]=pa|PTE_P|PTE_U|((flags&2)?PTE_W:0)|((flags&1)?0:NX);
    return 1;
}
static int cleanup(struct pmm *p) {
    clear_tables();int ok=1;
    while(nowned) if(!pmm_free(p,owned[--nowned])) ok=0;
    return ok;
}
static int prepare(struct pmm *p,const struct user_image *im,const uint8_t *image) {
    clear_tables();current_brk=USER_BRK_BASE;
    /* Share supervisor-only kernel mappings; user walks use private low PDPT. */
    const uint64_t *root=(const uint64_t *)0x90000,*pdpt=(const uint64_t *)0x91000;
    for(unsigned i=1;i<512;++i) user_tables[0][i]=root[i];
    user_tables[0][0]=(uintptr_t)user_tables[1]|7;
    for(unsigned i=0;i<512;++i) user_tables[1][i]=pdpt[i]&~UINT64_C(4);
    user_tables[1][1]=(uintptr_t)user_tables[2]|7;
    for(unsigned i=0;i<USER_PT_COUNT;++i)user_tables[2][i]=leaf_phys[i]|7;
    for(unsigned i=0;i<im->count;++i) {
        const struct user_segment *s=&im->seg[i];
        for(uint64_t off=0;off<s->memsz;off+=PAGE_SIZE) {
            size_t n=off<s->filesz?(size_t)(s->filesz-off):0;
            if(n>PAGE_SIZE) n=PAGE_SIZE;
            if(!load_page(p,s->va+off,n?image+s->offset+off:0,n,s->flags)) return 0;
        }
    }
    for(unsigned i=0;i<USER_STACK_PAGES;++i)if(!load_page(p,USER_STACK+i*PAGE_SIZE,0,0,6))return 0;
    return 1;
}
static int user_access(uint64_t va,uint64_t n,unsigned write) {
    if(!n) return 1;
    if(va<USER_BASE || va>=USER_TOP || n>USER_TOP-va) return 0;
    unsigned first=(unsigned)((va-USER_BASE)/PAGE_SIZE),last=(unsigned)((va+n-1-USER_BASE)/PAGE_SIZE);
    for(unsigned i=first;i<=last;++i) if((leaves[i]&(5|write))!=(5|write)) return 0;
    return 1;
}
static int copystr(uint64_t va,char *out,unsigned cap) {for(unsigned i=0;i<cap;++i) {if(!user_access(va+i,1,0)) return 0;out[i]=*(const char *)(uintptr_t)(va+i);if(!out[i]) return 1;}return 0;}
struct syscall_frame {uint64_t r15,r14,r13,r12,r11,r10,r9,r8,rbp,rdi,rsi,rdx,rcx,rbx,rax,rip,cs,rflags,rsp,ss;};
_Static_assert(offsetof(struct syscall_frame,cs)==128 && sizeof(struct syscall_frame)==160,"syscall ABI");
enum { FREE, READY, RUNNING, ZOMBIE, WAIT_RUN };
enum { REQ_NONE, REQ_RUN, REQ_FORK, REQ_EXEC, REQ_YIELD };
struct process {
    struct syscall_frame frame;
    _Alignas(16) uint8_t fp[512];
    uint64_t leaf[USER_PAGE_MAX],owned[USER_PAGE_MAX];
    unsigned slot[USER_PAGE_MAX],n,pid,ppid,state,result,wait_child,pgid,sid,execed;
    uint64_t brk,poll_deadline;unsigned polling;
    unsigned char desc[DESC_MAX];
    char cwd[256];
};
static struct process *procs;
/* BSP-owned, supervisor-only workspace backed by physical allocator pages. */
#define WORK_VA (VM_BASE+0x4000000)
#define WORK_BYTES (USER_PT_COUNT*PAGE_SIZE+USER_PAGE_MAX*sizeof(uint64_t)+P9_PROC_MAX*sizeof(struct process)+SOCK_MAX*sizeof(struct local_socket))
#define WORK_PAGES ((WORK_BYTES+PAGE_SIZE-1)/PAGE_SIZE)
_Static_assert(WORK_PAGES*PAGE_SIZE<=0x100000,"workspace must not overlap pmm tracking");
static uint64_t work_pages[WORK_PAGES];
static unsigned work_count;
void user_workspace_free(struct pmm *p){
    while(work_count){--work_count;if(!vm_unmap(WORK_VA+work_count*PAGE_SIZE)||!pmm_free(p,work_pages[work_count]))halt();}
    leaves=owned=0;procs=0;sockets=0;
}
int user_workspace_init(struct pmm *p){
    while(work_count<WORK_PAGES){uint64_t pa=pmm_alloc(p,0,UINT64_MAX);if(!pa)goto fail;
        uint64_t va=WORK_VA+work_count*PAGE_SIZE;
        if(!vm_map(va,pa,VM_WRITE)){pmm_free(p,pa);goto fail;}
        work_pages[work_count++]=pa;for(unsigned j=0;j<PAGE_SIZE;++j)((volatile uint8_t *)(uintptr_t)va)[j]=0;
    }
    leaves=(void *)(uintptr_t)WORK_VA;owned=leaves+USER_VPAGES;
    procs=(void *)(owned+USER_PAGE_MAX);sockets=(void *)(procs+P9_PROC_MAX);
    for(unsigned i=0;i<USER_PT_COUNT;++i)leaf_phys[i]=work_pages[i];
    return 1;
 fail:user_workspace_free(p);return 0;
}
static int busy(unsigned id) {
    for(unsigned i=0;i<DESC_MAX;++i) if(desc[i]==id) return 1;
    for(unsigned d=0;d<P9_PROC_MAX;++d) if(d!=current_slot && procs[d].state!=FREE && procs[d].state!=ZOMBIE)
        for(unsigned i=0;i<DESC_MAX;++i) if(procs[d].desc[i]==id) return 1;
    return 0;
}
/* In-memory local stream namespace; descriptors retain endpoints across fork/dup. */
static int socket_queued(unsigned id){
    for(unsigned i=0;i<SOCK_MAX;++i)if(sockets[i].state==SOCK_LISTEN && busy(SOCK_BASE+i))
        for(unsigned j=0;j<sockets[i].npending;++j)if(sockets[i].pending[j]==id)return 1;
    return 0;
}
static void socket_gc(void){
    for(unsigned i=0;i<SOCK_MAX;++i){unsigned id=SOCK_BASE+i;struct local_socket *s=&sockets[i];
        if(s->state==SOCK_FREE || busy(id) || socket_queued(id))continue;
        if(is_socket(s->peer) && sockets[s->peer-SOCK_BASE].peer==id)sockets[s->peer-SOCK_BASE].peer=0;
        s->state=SOCK_FREE;s->peer=s->npending=0;
    }
}
static unsigned socket_new(void){
    socket_gc();for(unsigned i=0;i<SOCK_MAX;++i)if(sockets[i].state==SOCK_FREE){
        struct local_socket *s=&sockets[i];s->state=SOCK_IDLE;s->peer=s->head=s->count=s->nonblock=s->backlog=s->npending=0;s->path[0]=0;s->tty_role=0;return SOCK_BASE+i;}
    return 0;
}
static unsigned socket_named(const char *path){
    for(unsigned i=0;i<SOCK_MAX;++i)if(sockets[i].state==SOCK_BOUND || sockets[i].state==SOCK_LISTEN){unsigned j=0;while(path[j] && path[j]==sockets[i].path[j])++j;if(path[j]==sockets[i].path[j])return SOCK_BASE+i;}
    return 0;
}
static int socket_path(uint64_t ptr,uint64_t len,char *path){
    if(len<4 || len>110 || !user_access(ptr,len,0))return 0;
    const uint8_t *p=(const void *)(uintptr_t)ptr;if(p[0]!=1 || p[1])return 0;
    for(unsigned i=0;i<len-2;++i){path[i]=(char)p[i+2];if(!path[i])return i>5 && path[0]=='/' && path[1]=='t' && path[2]=='m' && path[3]=='p' && path[4]=='/';}return 0;
}
static void socket_link(unsigned a,unsigned b){sockets[a-SOCK_BASE].state=SOCK_CONNECTED;sockets[a-SOCK_BASE].peer=b;sockets[b-SOCK_BASE].state=SOCK_CONNECTED;sockets[b-SOCK_BASE].peer=a;}
extern int console_trygetchar(void);
static struct ttyline *tty_for(unsigned id){
    if((id && id<4)||dev_kind(id)==DEV_TTY)return &console_tty;
    if(is_socket(id)){struct local_socket *s=&sockets[id-SOCK_BASE];if(s->tty_role==2)return &s->tty;if(s->tty_role==1 && s->peer)return &sockets[s->peer-SOCK_BASE].tty;}
    return 0;
}
static void socket_put(struct local_socket *s,uint8_t c){s->data[(s->head+s->count++)%SOCK_CAP]=c;}
static void console_feed(void){
    if(console_pending<0)console_pending=console_trygetchar();
    if(console_pending>=0){uint8_t e[3];unsigned n;if(tty_input(&console_tty,(uint8_t)console_pending,e,&n)){console_pending=-1;console_write((const char *)e,n);}}
}
/* PTY master injects input; slave writes terminal output. */
static unsigned pty_write(struct local_socket *s,struct local_socket *to,const uint8_t *b,unsigned count){
    unsigned i=0;for(;i<count;++i){uint8_t c=b[i];
        if(s->tty_role==1){uint8_t e[3];unsigned n;if((to->tty.attr.c_lflag&ECHO)&&SOCK_CAP-s->count<3)break;
            if(!tty_input(&to->tty,c,e,&n))break;
            for(unsigned j=0;j<n;++j)socket_put(s,e[j]);}
        else {unsigned cr=c=='\n' && (s->tty.attr.c_oflag&(OPOST|ONLCR))==(OPOST|ONLCR);if(SOCK_CAP-to->count<1+cr)break;if(cr)socket_put(to,'\r');socket_put(to,c);}
    }return i;
}
static unsigned ready_events(unsigned id,unsigned events){
    if(!id)return P9_POLLNVAL;
    if(is_socket(id)){struct local_socket *s=&sockets[id-SOCK_BASE];
        if(s->state==SOCK_LISTEN)return s->npending?(events&P9_POLLIN):0;
        if(s->state!=SOCK_CONNECTED)return 0;
        unsigned r=((s->tty_role==2?tty_ready(&s->tty):s->count!=0) || !s->peer)?events&P9_POLLIN:0;
        if(!s->peer)return r|P9_POLLHUP;
        struct local_socket *to=&sockets[s->peer-SOCK_BASE];
        if(s->tty_role==1?(!to->tty.eof && to->tty.count<TTY_CAP && (!(to->tty.attr.c_lflag&ECHO)||SOCK_CAP-s->count>=3)):(SOCK_CAP-to->count>=(s->tty_role==2?2u:1u)))r|=events&P9_POLLOUT;
        return r;
    }
    if(id>=PIPE_BASE && id<DEV_BASE){struct pipebuf *b=&pipes[(id-PIPE_BASE)/2];
        if((id-PIPE_BASE)%2)return !busy(id-1)?P9_POLLERR:(b->count<sizeof(b->data)?events&P9_POLLOUT:0);
        return ((b->count || !busy(id+1))?events&P9_POLLIN:0)|(!busy(id+1)?P9_POLLHUP:0);
    }
    if(id>=4 && id<PIPE_BASE)return (files[id-4].access!=1?events&P9_POLLIN:0)|(files[id-4].access?events&P9_POLLOUT:0);
    if(dev_kind(id)==DEV_NULL || dev_kind(id)==DEV_ZERO)return (dev_mode(id)!=1?events&P9_POLLIN:0)|(dev_mode(id)!=0?events&P9_POLLOUT:0);
    unsigned r=0;if((events&P9_POLLIN) && (id==1||(dev_kind(id)==DEV_TTY&&dev_mode(id)!=1))){console_feed();if(tty_ready(&console_tty))r|=P9_POLLIN;}
    if(id==2||id==3||(dev_kind(id)==DEV_TTY&&dev_mode(id)!=0))r|=events&P9_POLLOUT;
    return r;
}
static struct {char path[256],args[16][128],env[8][128];unsigned argc,envc,pending;} request;
extern void user_resume(const struct syscall_frame *,uint64_t);
extern int console_trygetchar(void);
extern void scheduler_timer_start(void),scheduler_timer_stop(void);
extern int power_request(unsigned);
static unsigned empty_proc(void) {for(unsigned i=0;i<P9_PROC_MAX;++i)if(procs[i].state==FREE)return i;return P9_PROC_MAX;}
static int defer(struct syscall_frame *f,int retry) {
    procs[current_slot].frame=*f;
    if(retry)procs[current_slot].frame.rip-=2;
    request.pending=REQ_YIELD;return 1;
}
/* interrupt frame has vector and error words between registers and iret frame */
int user_preempt(const uint64_t *v) {
    if(!scheduling || !active || (v[18]&3)!=3 || (v[15]!=32 && v[15]!=64))return 0;
    procs[current_slot].frame=(struct syscall_frame){v[0],v[1],v[2],v[3],v[4],v[5],v[6],v[7],v[8],v[9],v[10],v[11],v[12],v[13],v[14],v[17],v[18],v[19],v[20],v[21]};
    request.pending=REQ_YIELD;return 1;
}
static int copyvec(uint64_t v,char a[][128],unsigned cap,unsigned *count) {
    *count=0;if(!v) return 1;
    for(unsigned i=0;i<=cap;++i) {if(!user_access(v+i*8,8,0)) return 0;uint64_t p=*(const uint64_t *)(uintptr_t)(v+i*8);if(!p) return 1;if(i==cap || !copystr(p,a[i],128)) return 0;++*count;}return 0;
}
static void display_drop(unsigned pid){if(fb_owned(pid)){ps2_graphics_stop();fb_release(pid);}}
static void invalidate_user(uint64_t va){__asm__ volatile("invlpg (%0)"::"r"(va):"memory");}
static void remove_page(unsigned i){
    uint64_t pa=leaves[i]&UINT64_C(0x000ffffffffff000);unsigned j=0;
    while(j<nowned && owned[j]!=pa)++j;
    if(j==nowned)halt();
    leaves[i]=0;invalidate_user(USER_BASE+(uint64_t)i*PAGE_SIZE);
    owned[j]=owned[--nowned];if(!pmm_free(current_pmm,pa))halt();
}
/* Fixed anonymous arena: private, zero-filled, writable and NX. */
static uint64_t map_user(uint64_t len){
    if(!len || len>USER_LIMIT-USER_MAP_BASE)return (uint64_t)-22;
    unsigned n=(unsigned)((len+PAGE_SIZE-1)/PAGE_SIZE),first=(USER_MAP_BASE-USER_BASE)/PAGE_SIZE,last=(USER_LIMIT-USER_BASE)/PAGE_SIZE;
    if(n>USER_PAGE_MAX-nowned)return (uint64_t)-12;
    for(unsigned i=first;i+n<=last;++i){unsigned j=0;while(j<n && !leaves[i+j])++j;
        if(j<n){i+=j;continue;}
        for(j=0;j<n;++j){uint64_t va=USER_BASE+(uint64_t)(i+j)*PAGE_SIZE;
            if(!load_page(current_pmm,va,0,0,6)){while(j)remove_page(i+--j);return (uint64_t)-12;}
            invalidate_user(va);
        }return USER_BASE+(uint64_t)i*PAGE_SIZE;
    }return (uint64_t)-12;
}
static int unmap_user(uint64_t va,uint64_t len){
    if(va<USER_MAP_BASE || va>=USER_LIMIT || va%PAGE_SIZE || !len || len>USER_LIMIT-va)return -22;
    unsigned i=(unsigned)((va-USER_BASE)/PAGE_SIZE),n=(unsigned)((len+PAGE_SIZE-1)/PAGE_SIZE);
    for(unsigned j=0;j<n;++j)if(!leaves[i+j])return -22;
    for(unsigned j=0;j<n;++j)remove_page(i+j);
    return 0;
}
static int protect_user(uint64_t va,uint64_t len,unsigned prot){
    if(va<USER_MAP_BASE || va>=USER_LIMIT || va%PAGE_SIZE || !len || len>USER_LIMIT-va || (prot!=1 && prot!=3))return -22;
    unsigned i=(unsigned)((va-USER_BASE)/PAGE_SIZE),n=(unsigned)((len+PAGE_SIZE-1)/PAGE_SIZE);
    for(unsigned j=0;j<n;++j)if(!(leaves[i+j]&PTE_P))return -22;
    for(unsigned j=0;j<n;++j){leaves[i+j]=(leaves[i+j]&~UINT64_C(2))|((prot&2)?PTE_W:0);invalidate_user(va+(uint64_t)j*PAGE_SIZE);}return 0;
}
/* byte-granular break; mapped pages remain separate from mmap */
static uint64_t change_brk(uint64_t end){
    if(!end)return current_brk;
    if(end<USER_BRK_BASE || end>USER_MAP_BASE)return (uint64_t)-22;
    unsigned old=(unsigned)((current_brk-USER_BASE+PAGE_SIZE-1)/PAGE_SIZE),next=(unsigned)((end-USER_BASE+PAGE_SIZE-1)/PAGE_SIZE);
    if(next>old){
        if(next-old>USER_PAGE_MAX-nowned)return (uint64_t)-12;
        for(unsigned i=old;i<next;++i){uint64_t va=USER_BASE+i*PAGE_SIZE;
            if(!load_page(current_pmm,va,0,0,6)){while(i>old)remove_page(--i);return (uint64_t)-12;}invalidate_user(va);}
    }else for(unsigned i=next;i<old;++i)remove_page(i);
    current_brk=end;return end;
}
int user_syscall(struct syscall_frame *f) {
    if(!active || (f->cs&3)!=3) halt();
    switch(f->rax) {
    case P9_SYS_BRK: f->rax=change_brk(f->rdi);break;
    case P9_SYS_GETPGID: case P9_SYS_GETSID: case P9_SYS_SETPGID: case P9_SYS_SETSID: {
        if(!scheduling){f->rax=(uint64_t)-38;break;}
        struct process *me=&procs[current_slot];
        if(f->rax==P9_SYS_SETSID){int leader=0;for(unsigned i=0;i<P9_PROC_MAX;++i)if(procs[i].state!=FREE && procs[i].pgid==me->pid)leader=1;
            if(leader){f->rax=(uint64_t)-1;break;}me->sid=me->pgid=me->pid;f->rax=me->sid;break;}
        if(f->rdi>INT32_MAX || (f->rax==P9_SYS_SETPGID && f->rsi>INT32_MAX)){f->rax=(uint64_t)-22;break;}
        unsigned target=f->rdi?(unsigned)f->rdi:me->pid,i;
        for(i=0;i<P9_PROC_MAX;++i)if(procs[i].state!=FREE && procs[i].pid==target)break;
        if(i==P9_PROC_MAX){f->rax=(uint64_t)-3;break;}
        struct process *p=&procs[i];
        if(f->rax==P9_SYS_GETPGID){f->rax=p->pgid;break;}
        if(f->rax==P9_SYS_GETSID){f->rax=p->sid;break;}
        if(p!=me && p->ppid!=me->pid){f->rax=(uint64_t)-3;break;}
        if(p!=me && p->execed){f->rax=(uint64_t)-13;break;}
        if(p->sid!=me->sid || p->pid==p->sid || p->state==ZOMBIE){f->rax=(uint64_t)-1;break;}
        unsigned group=f->rsi?(unsigned)f->rsi:p->pid;
        if(group!=p->pid){unsigned j;for(j=0;j<P9_PROC_MAX;++j)if(procs[j].state!=FREE && procs[j].sid==me->sid && procs[j].pgid==group)break;
            if(j==P9_PROC_MAX){f->rax=(uint64_t)-1;break;}}
        p->pgid=group;f->rax=0;break;
    }
    case P9_SYS_MPROTECT: f->rax=f->rdx>3?(uint64_t)-22:(uint64_t)(int64_t)protect_user(f->rdi,f->rsi,(unsigned)f->rdx);break;
    case P9_SYS_TTYCTL: {
        unsigned id=descriptor(f->rdi);if(!id){f->rax=(uint64_t)-9;break;}
        if(scheduling)socket_gc();
        struct ttyline *t=tty_for(id);if(!t){f->rax=(uint64_t)-25;break;}
        switch(f->rsi){
        case P9_TTY_GET: case P9_TTY_SET: case P9_TTY_SETFLUSH:
            if(!user_access(f->rdx,sizeof(struct termios),f->rsi==P9_TTY_GET?PTE_W:0)){f->rax=(uint64_t)-14;break;}
            if(f->rsi==P9_TTY_GET){*(struct termios *)(uintptr_t)f->rdx=t->attr;f->rax=0;}
            else {f->rax=tty_set(t,(const struct termios *)(uintptr_t)f->rdx,f->rsi==P9_TTY_SETFLUSH)?0:(uint64_t)-22;if(!f->rax && t==&console_tty && f->rsi==P9_TTY_SETFLUSH)console_pending=-1;}break;
        case P9_TTY_GETWIN: case P9_TTY_SETWIN:
            if(!user_access(f->rdx,sizeof(struct winsize),f->rsi==P9_TTY_GETWIN?PTE_W:0)){f->rax=(uint64_t)-14;break;}
            if(f->rsi==P9_TTY_GETWIN)*(struct winsize *)(uintptr_t)f->rdx=t->win;else t->win=*(const struct winsize *)(uintptr_t)f->rdx;f->rax=0;break;
        case P9_TTY_FLUSHIN:tty_flush(t);if(t==&console_tty)console_pending=-1;f->rax=0;break;
        default:f->rax=(uint64_t)-22;break;
        }break;
    }
    case P9_SYS_OPENPTY: case P9_SYS_SOCKET: case P9_SYS_SOCKETPAIR: {
        if(!scheduling || (f->rax==P9_SYS_SOCKET && (f->rdi!=1 || f->rsi!=1 || f->rdx))){f->rax=(uint64_t)-22;break;}
        int pty=f->rax==P9_SYS_OPENPTY,pair=pty||f->rax==P9_SYS_SOCKETPAIR;unsigned a=slot(),b=a+1;
        while(b<DESC_MAX && desc[b])++b;
        if(pair && !user_access(f->rdi,8,PTE_W)){f->rax=(uint64_t)-14;break;}
        if(a>=DESC_MAX || (pair && b>=DESC_MAX)){f->rax=(uint64_t)-24;break;}
        unsigned x=socket_new();if(!x){f->rax=(uint64_t)-24;break;}desc[a]=x;
        if(!pair){f->rax=a;break;}
        unsigned y=socket_new();if(!y){desc[a]=0;socket_gc();f->rax=(uint64_t)-24;break;}desc[b]=y;socket_link(x,y);
        if(pty){sockets[x-SOCK_BASE].tty_role=1;sockets[y-SOCK_BASE].tty_role=2;tty_init(&sockets[y-SOCK_BASE].tty,1);}
        uint32_t *out=(void *)(uintptr_t)f->rdi;out[0]=a;out[1]=b;f->rax=0;break;
    }
    case P9_SYS_BIND: case P9_SYS_CONNECT: case P9_SYS_LISTEN: case P9_SYS_ACCEPT: case P9_SYS_FCNTL: {
        socket_gc();unsigned id=descriptor(f->rdi);if(!is_socket(id)){f->rax=(uint64_t)-88;break;}
        struct local_socket *s=&sockets[id-SOCK_BASE];
        if(s->tty_role && f->rax!=P9_SYS_FCNTL){f->rax=(uint64_t)-88;break;}
        if(f->rax==P9_SYS_FCNTL){if(f->rsi==3)f->rax=2|(s->nonblock?P9_O_NONBLOCK:0);else if(f->rsi==4 && !(f->rdx&~(uint64_t)(2|P9_O_NONBLOCK))){s->nonblock=!!(f->rdx&P9_O_NONBLOCK);f->rax=0;}else f->rax=(uint64_t)-22;break;}
        if(f->rax==P9_SYS_LISTEN){if(s->state!=SOCK_BOUND || !f->rsi || f->rsi>SOCK_QUEUE){f->rax=(uint64_t)-22;break;}s->state=SOCK_LISTEN;s->backlog=(unsigned)f->rsi;f->rax=0;break;}
        if(f->rax==P9_SYS_ACCEPT){if(s->state!=SOCK_LISTEN){f->rax=(uint64_t)-22;break;}if(f->rsi || f->rdx){f->rax=(uint64_t)-22;break;}if(!s->npending){if(s->nonblock){f->rax=(uint64_t)-11;break;}return defer(f,1);}unsigned fd=slot();if(fd==DESC_MAX){f->rax=(uint64_t)-24;break;}desc[fd]=s->pending[0];for(unsigned j=1;j<s->npending;++j)s->pending[j-1]=s->pending[j];--s->npending;f->rax=fd;break;}
        char path[108];if(s->state!=SOCK_IDLE || !socket_path(f->rsi,f->rdx,path)){f->rax=(uint64_t)-22;break;}
        unsigned other=socket_named(path);
        if(f->rax==P9_SYS_BIND){if(other){f->rax=(uint64_t)-98;break;}for(unsigned j=0;(s->path[j]=path[j]);++j){}s->state=SOCK_BOUND;f->rax=0;break;}
        if(!other || sockets[other-SOCK_BASE].state!=SOCK_LISTEN){f->rax=(uint64_t)-111;break;}
        struct local_socket *listener=&sockets[other-SOCK_BASE];if(listener->npending>=listener->backlog){f->rax=(uint64_t)-11;break;}
        unsigned server=socket_new();if(!server){f->rax=(uint64_t)-24;break;}socket_link(id,server);listener->pending[listener->npending++]=server;f->rax=0;break;
    }
    case P9_SYS_POLL: {
        if(!scheduling || f->rsi>DESC_MAX || (int64_t)f->rdx< -1 || (int64_t)f->rdx>INT32_MAX || !user_access(f->rdi,f->rsi*sizeof(struct p9_pollfd),PTE_W)){f->rax=(uint64_t)-22;break;}
        socket_gc();struct p9_pollfd *fds=(void *)(uintptr_t)f->rdi;unsigned count=0;
        for(unsigned i=0;i<f->rsi;++i){fds[i].revents=fds[i].fd<0?0:(int16_t)ready_events(descriptor((unsigned)fds[i].fd),(unsigned)fds[i].events);if(fds[i].revents)++count;}
        struct process *s=&procs[current_slot];uint64_t now=clock_ns();
        if(!s->polling){s->polling=1;s->poll_deadline=f->rdx==UINT64_MAX?UINT64_MAX:now+f->rdx*1000000;}
        if(count || now>=s->poll_deadline){s->polling=0;f->rax=count;break;}return defer(f,1);
    }
    case P9_SYS_FB_INFO: {
        if(!user_access(f->rdi,sizeof(struct p9_fbinfo),PTE_W)){f->rax=(uint64_t)-14;break;}
        struct p9_fbinfo info;if(!fb_info(&info)){f->rax=(uint64_t)-19;break;}
        *(struct p9_fbinfo *)(uintptr_t)f->rdi=info;f->rax=0;break;
    }
    case P9_SYS_FB_CLAIM:
        if(!scheduling || f->rdi>1){f->rax=(uint64_t)-22;break;}
        if(f->rdi){if(!fb_active()){f->rax=(uint64_t)-19;break;}if(!fb_claim(current_pid)){f->rax=(uint64_t)-16;break;}f->rax=ps2_graphics_start();}
        else {if(!fb_owned(current_pid)){f->rax=(uint64_t)-13;break;}display_drop(current_pid);f->rax=0;}break;
    case P9_SYS_FB_SPAN:
        if(!fb_owned(current_pid)){f->rax=(uint64_t)-13;break;}
        if(f->rdx>1024 || (f->rsi&3)){f->rax=(uint64_t)-22;break;}
        if(!user_access(f->rsi,f->rdx*4,0)){f->rax=(uint64_t)-14;break;}
        f->rax=fb_span(current_pid,f->rdi,(const uint32_t *)(uintptr_t)f->rsi,(unsigned)f->rdx)?f->rdx:(uint64_t)-22;break;
    case P9_SYS_INPUT:
        if(!fb_owned(current_pid)){f->rax=(uint64_t)-13;break;}
        if(!user_access(f->rdi,sizeof(struct p9_input),PTE_W)){f->rax=(uint64_t)-14;break;}
        {struct p9_input e;int r=ps2_graphics_event(&e);if(r)*(struct p9_input *)(uintptr_t)f->rdi=e;f->rax=r;}break;
    case P9_SYS_MAP: f->rax=map_user(f->rdi);break;
    case P9_SYS_UNMAP: f->rax=(uint64_t)(int64_t)unmap_user(f->rdi,f->rsi);break;
    case P9_SYS_STAT: {
        char raw[256],path[256];struct fsnode n;
        if(!user_access(f->rsi,sizeof(struct p9_stat),PTE_W) || !copystr(f->rdi,raw,sizeof(raw))){f->rax=(uint64_t)-14;break;}
        if(!path_join(raw,path)){f->rax=(uint64_t)-2;break;}
        unsigned kind=devfs_lookup(path);
        if(kind==DEV_DIR)n=(struct fsnode){.mode=FS_DIR|0555,.ino=UINT32_MAX};
        else if(kind)n=(struct fsnode){.mode=0020600};
        else if(!fs_lookup(&rootfs,path,&n)){f->rax=(uint64_t)-2;break;}
        *(struct p9_stat *)(uintptr_t)f->rsi=(struct p9_stat){n.size,n.mode,n.ino};f->rax=0;break;
    }
    case P9_SYS_EXIT: status=(unsigned)(f->rdi&255);exited=1;return 1;
    case P9_SYS_GETPID: f->rax=current_pid;break;
    case P9_SYS_GETPPID: f->rax=ppid;break;
    case P9_SYS_YIELD: if(scheduling){f->rax=0;return defer(f,0);} f->rax=0;break;
    case P9_SYS_FORK:
        if(!scheduling || empty_proc()==P9_PROC_MAX) {f->rax=(uint64_t)-11;break;}
        procs[current_slot].frame=*f;request.pending=REQ_FORK;return 1;
    case P9_SYS_WAITPID: {
        if(!scheduling || (f->rdx&~P9_WNOHANG) || (f->rdi==0) || ((int64_t)f->rdi < -1)) {f->rax=(uint64_t)-22;break;}
        if(f->rsi && !user_access(f->rsi,4,PTE_W)){f->rax=(uint64_t)-14;break;}
        int found=0;unsigned i;
        for(i=0;i<P9_PROC_MAX;++i)if(procs[i].state!=FREE && procs[i].ppid==current_pid && (f->rdi==UINT64_MAX || f->rdi==procs[i].pid)){found=1;if(procs[i].state==ZOMBIE)break;}
        if(i<P9_PROC_MAX){if(f->rsi)*(uint32_t *)(uintptr_t)f->rsi=procs[i].result;f->rax=procs[i].pid;procs[i].state=FREE;break;}
        if(!found){f->rax=(uint64_t)-10;break;}
        if(f->rdx&P9_WNOHANG){f->rax=0;break;}
        return defer(f,1);
    }
    case P9_SYS_PS: {
        if(f->rsi>P9_PROC_MAX || !user_access(f->rdi,f->rsi*sizeof(struct p9_procinfo),PTE_W)){f->rax=(uint64_t)-14;break;}
        unsigned n=0;struct p9_procinfo *out=(void *)(uintptr_t)f->rdi;
        for(unsigned i=0;i<P9_PROC_MAX && n<f->rsi;++i)if(procs[i].state!=FREE)out[n++]=(struct p9_procinfo){procs[i].pid,procs[i].ppid,procs[i].state};
        f->rax=n;break;
    }
    case P9_SYS_KILL: {
        unsigned i;for(i=0;i<P9_PROC_MAX;++i)if(procs[i].state!=FREE && procs[i].state!=ZOMBIE && procs[i].pid==f->rdi)break;
        if(i==P9_PROC_MAX){f->rax=(uint64_t)-3;break;}
        if(!f->rsi){f->rax=0;break;}
        if((f->rsi!=9 && f->rsi!=15) || procs[i].pid==1){f->rax=(uint64_t)-22;break;}
        if(i==current_slot){exited=0;termination_signal=(unsigned)f->rsi;return 1;}
        display_drop(procs[i].pid);
        for(unsigned j=0;j<procs[i].n;++j)if(!pmm_free(current_pmm,procs[i].owned[j]))halt();
        procs[i].n=0;procs[i].result=(unsigned)f->rsi;procs[i].state=ZOMBIE;f->rax=0;break;
    }
    case P9_SYS_POWER: f->rax=f->rdi>2?(uint64_t)-22:(uint64_t)power_request((unsigned)f->rdi);break;
    case P9_SYS_PIPE: {
        if(!user_access(f->rdi,2*sizeof(uint32_t),PTE_W)){f->rax=(uint64_t)-14;break;}
        unsigned r=slot(),w=r+1;while(w<DESC_MAX && desc[w])++w;
        unsigned j=0;while(j<PIPE_MAX && (busy(PIPE_BASE+2*j)||busy(PIPE_BASE+2*j+1)))++j;
        if(r>=DESC_MAX || w>=DESC_MAX || j==PIPE_MAX){f->rax=(uint64_t)-24;break;}
        pipes[j].count=pipes[j].head=0;desc[r]=PIPE_BASE+2*j;desc[w]=PIPE_BASE+2*j+1;
        uint32_t *out=(void *)(uintptr_t)f->rdi;out[0]=r;out[1]=w;f->rax=0;break;
    }
    case P9_SYS_FSINFO: {
        if(!user_access(f->rdi,sizeof(struct p9_fsinfo),PTE_W)){f->rax=(uint64_t)-14;break;}
        struct ufs_space a;if(!ufs_audit(&rootfs,&a)){f->rax=(uint64_t)-5;break;}
        *(struct p9_fsinfo *)(uintptr_t)f->rdi=(struct p9_fsinfo){a.free_blocks,a.free_frags,a.free_inodes,a.first_block,a.first_inode};f->rax=0;break;
    }
    case P9_SYS_CHMOD: case P9_SYS_RENAME: {
        if(!rootfs.metadata){f->rax=(uint64_t)-30;break;}
        char raw[256],path[256],to[256];
        if(!copystr(f->rdi,raw,sizeof(raw)) || !path_join(raw,path)){f->rax=(uint64_t)-22;break;}
        if(f->rax==P9_SYS_CHMOD){f->rax=f->rsi<=0777 && ufs_chmod(&rootfs,path,(unsigned)f->rsi)?0:(uint64_t)-22;break;}
        if(!copystr(f->rsi,raw,sizeof(raw)) || !path_join(raw,to)){f->rax=(uint64_t)-22;break;}
        f->rax=(rootfs.allocation?ufs_move(&rootfs,path,to):ufs_rename(&rootfs,path,to))?0:(uint64_t)-22;break;
    }
    case P9_SYS_ALLOC_ENABLED: f->rax=rootfs.allocation;break;
    case P9_SYS_UNLINK: case P9_SYS_MKDIR: case P9_SYS_RMDIR: {
        char raw[256],path[256];struct fsnode n;
        if(!rootfs.allocation){f->rax=(uint64_t)-30;break;}
        if(!copystr(f->rdi,raw,sizeof(raw)) || !path_join(raw,path) || !ufs_alloc_path(path)){f->rax=(uint64_t)-22;break;}
        if(f->rax==P9_SYS_MKDIR){f->rax=f->rsi<=0777 && ufs_mkdir(&rootfs,path,(unsigned)f->rsi)?0:(uint64_t)-28;break;}
        if(!fs_lookup(&rootfs,path,&n)){f->rax=(uint64_t)-2;break;}
        int inuse=0;for(unsigned j=0;j<FD_MAX;++j)if(busy(j+4) && files[j].node.ino==n.ino)inuse=1;
        if(f->rax==P9_SYS_RMDIR){for(unsigned j=0;j<P9_PROC_MAX;++j){if(procs[j].state==FREE || procs[j].state==ZOMBIE)continue;
                const char *p=j==current_slot?cwd:procs[j].cwd;unsigned k=0;while(path[k] && path[k]==p[k])++k;if(!path[k] && (!p[k] || p[k]=='/'))inuse=1;}}
        if(inuse){f->rax=(uint64_t)-16;break;}
        f->rax=(f->rax==P9_SYS_UNLINK?ufs_remove(&rootfs,path):ufs_rmdir(&rootfs,path))?0:(uint64_t)-22;break;
    }
    case P9_SYS_FTRUNCATE: {
        unsigned id=descriptor(f->rdi);
        if(id<4 || id>=PIPE_BASE || !files[id-4].access || !files[id-4].tmp){f->rax=(uint64_t)-9;break;}
        if(!rootfs.metadata){f->rax=(uint64_t)-30;break;}
        f->rax=(rootfs.allocation?ufs_small_resize(&rootfs,&files[id-4].node,f->rsi):ufs_resize(&rootfs,&files[id-4].node,f->rsi))?0:(uint64_t)-28;break;
    }
    case P9_SYS_SYNC: case P9_SYS_FSYNC: {
        if(f->rax==P9_SYS_FSYNC){unsigned id=descriptor(f->rdi);if(id<4 || id>=PIPE_BASE || files[id-4].devdir){f->rax=(uint64_t)-9;break;}}
        f->rax=(!rootfs.writable || volume_flush(&rootfs.vol))?0:(uint64_t)-5;break;
    }
    case P9_SYS_WRITE: {
        unsigned id=descriptor(f->rdi);
        if(!id || (!is_socket(id) && id!=2 && id!=3 && !(id>=4 && id<PIPE_BASE && files[id-4].access!=0) && !(id>=DEV_BASE && id<SOCK_BASE && dev_mode(id)!=0) && !(id>=PIPE_BASE && id<DEV_BASE && (id-PIPE_BASE)%2))){f->rax=(uint64_t)-9;break;}
        if(f->rdx>1024){f->rax=(uint64_t)-22;break;}
        if(!user_access(f->rsi,f->rdx,0)){f->rax=(uint64_t)-14;break;}
        if(!f->rdx){f->rax=0;break;}
        if(is_socket(id)){socket_gc();struct local_socket *s=&sockets[id-SOCK_BASE];if(s->state!=SOCK_CONNECTED){f->rax=(uint64_t)-107;break;}if(!s->peer){f->rax=(uint64_t)-32;break;}
            struct local_socket *to=&sockets[s->peer-SOCK_BASE];
            if(s->tty_role){unsigned n=pty_write(s,to,(const uint8_t *)(uintptr_t)f->rsi,(unsigned)f->rdx);if(n){f->rax=n;break;}if(s->nonblock){f->rax=(uint64_t)-11;break;}return defer(f,1);}
            unsigned n=SOCK_CAP-to->count;if(!n){if(s->nonblock){f->rax=(uint64_t)-11;break;}return defer(f,1);}if(n>f->rdx)n=(unsigned)f->rdx;
            for(unsigned i=0;i<n;++i)to->data[(to->head+to->count+i)%SOCK_CAP]=((const uint8_t *)(uintptr_t)f->rsi)[i];
            to->count+=n;f->rax=n;break;}
        if(id>=4 && id<PIPE_BASE){
            struct openfile *of=&files[id-4];
            if(!rootfs.writable){f->rax=(uint64_t)-30;break;}
            if(!fs_inode(&rootfs,of->node.ino,&of->node)){f->rax=(uint64_t)-5;break;}
            if(rootfs.allocation && of->tmp){
                if(of->append)of->offset=of->node.size;
                if(of->offset>of->node.size || f->rdx>UINT64_MAX-of->offset){f->rax=(uint64_t)-28;break;}
                if(f->rdx>of->node.size-of->offset && !ufs_small_resize(&rootfs,&of->node,of->offset+f->rdx)){f->rax=(uint64_t)-28;break;}
            } else if(of->append){if(!of->tmp || !ufs_append(&rootfs,&of->node,(const void *)(uintptr_t)f->rsi,(size_t)f->rdx)){f->rax=(uint64_t)-28;break;}of->offset=of->node.size;f->rax=f->rdx;break;}
            if(of->offset>of->node.size || f->rdx>of->node.size-of->offset){f->rax=(uint64_t)-28;break;}
            if(!fs_write(&rootfs,&of->node,of->offset,(const void *)(uintptr_t)f->rsi,(size_t)f->rdx)){f->rax=(uint64_t)-5;break;}
            of->offset+=f->rdx;f->rax=f->rdx;break;
        }
        if(id>=PIPE_BASE && id<DEV_BASE){
            if(!busy(id-1)){f->rax=(uint64_t)-32;break;}
            struct pipebuf *b=&pipes[(id-PIPE_BASE)/2];unsigned n=sizeof(b->data)-b->count;
            if(!n || (f->rdx<=sizeof(b->data) && n<f->rdx))return defer(f,1);
            if(n>f->rdx)n=(unsigned)f->rdx;
            for(unsigned i=0;i<n;++i)b->data[(b->head+b->count+i)%sizeof(b->data)]=((const uint8_t *)(uintptr_t)f->rsi)[i];
            b->count+=n;f->rax=n;break;
        }
        if(id==2 || id==3 || dev_kind(id)==DEV_TTY)console_write((const char *)(uintptr_t)f->rsi,(size_t)f->rdx);
        f->rax=f->rdx;break;
    }
    case P9_SYS_OPEN: {
        unsigned flags=(unsigned)f->rsi,access=flags&3;
        if(f->rsi>127 || access>2 || (flags&~(3u|P9_O_APPEND|P9_O_CREAT|P9_O_TRUNC|P9_O_EXCL)) || ((flags&(P9_O_APPEND|P9_O_TRUNC)) && !access) || ((flags&P9_O_EXCL) && !(flags&P9_O_CREAT))) {f->rax=(uint64_t)-22;break;}
        if(!rootfs.type) {f->rax=(uint64_t)-2;break;}
        char raw[256],path[256];if(!copystr(f->rdi,raw,sizeof(raw))) {f->rax=(uint64_t)-14;break;}
        if(!path_join(raw,path)){f->rax=(uint64_t)-2;break;}
        unsigned fd=slot(),id=4;
        if(fd==DESC_MAX){f->rax=(uint64_t)-24;break;}
        unsigned kind=devfs_lookup(path),dev=kind==DEV_NULL_NODE?DEV_NULL:kind==DEV_ZERO_NODE?DEV_ZERO:kind==DEV_CONSOLE_NODE?DEV_TTY:0;
        if(dev){if(flags&P9_O_EXCL){f->rax=(uint64_t)-17;break;}desc[fd]=dev+access;f->rax=fd;break;}
        if(access && !rootfs.writable){f->rax=(uint64_t)-30;break;}
        while(id<FD_MAX+4 && busy(id)) ++id;
        if(fd==DESC_MAX || id==FD_MAX+4) {f->rax=(uint64_t)-24;break;}
        struct fsnode node;
        if(kind==DEV_DIR)node=(struct fsnode){.mode=FS_DIR|0555,.ino=UINT32_MAX};
        else if(!fs_lookup(&rootfs,path,&node)) {
            if(!(flags&P9_O_CREAT)){f->rax=(uint64_t)-2;break;}
            if(!rootfs.allocation || !ufs_alloc_path(path)){f->rax=(uint64_t)-30;break;}
            if(f->rdx>0666 || !ufs_create(&rootfs,path,(unsigned)f->rdx,&node)){f->rax=(uint64_t)-28;break;}
        } else if((flags&P9_O_EXCL) && (flags&P9_O_CREAT)){f->rax=(uint64_t)-17;break;}
        if((node.mode&FS_TYPE)!=FS_REG && (node.mode&FS_TYPE)!=FS_DIR){f->rax=(uint64_t)-2;break;}
        if(access && ((node.mode&FS_TYPE)!=FS_REG || !(node.mode&0222) || (node.mode&0111))){f->rax=(uint64_t)-13;break;}
        unsigned tmp=rootfs.allocation?ufs_alloc_path(path):ufs_tmp_path(path);
        if((flags&P9_O_TRUNC) && (!rootfs.allocation || !tmp || !ufs_small_resize(&rootfs,&node,0))){f->rax=(uint64_t)-30;break;}
        if((flags&P9_O_APPEND) && (!rootfs.metadata || !tmp)){f->rax=(uint64_t)-30;break;}
        files[id-4].append=!!(flags&P9_O_APPEND);files[id-4].tmp=tmp;files[id-4].access=access;files[id-4].node=node;files[id-4].offset=0;files[id-4].devdir=kind==DEV_DIR;desc[fd]=id;f->rax=fd;break;
    }
    case P9_SYS_RUN: case P9_SYS_EXECVE: {
        if(!scheduling || (f->rax==P9_SYS_RUN && empty_proc()==P9_PROC_MAX)) {f->rax=(uint64_t)-11;break;}
        char raw[256];if(!copystr(f->rdi,raw,sizeof(raw)) || !path_join(raw,request.path) || !copyvec(f->rsi,request.args,16,&request.argc) || !copyvec(f->rdx,request.env,8,&request.envc) || !request.argc) {f->rax=(uint64_t)-22;break;}
        procs[current_slot].frame=*f;request.pending=f->rax==P9_SYS_RUN?REQ_RUN:REQ_EXEC;return 1;
    }
    case P9_SYS_CHDIR: {
        char raw[256],path[256];struct fsnode n;
        if(!copystr(f->rdi,raw,sizeof(raw))) {f->rax=(uint64_t)-14;break;}
        if(!path_join(raw,path) || !fs_lookup(&rootfs,path,&n) || (n.mode&FS_TYPE)!=FS_DIR) {f->rax=(uint64_t)-2;break;}
        for(unsigned i=0;(cwd[i]=path[i]);++i) {} f->rax=0;break;
    }
    case P9_SYS_GETCWD: {
        unsigned n=0;while(cwd[n]) ++n;++n;
        if(f->rsi<n) {f->rax=(uint64_t)-34;break;}
        if(!user_access(f->rdi,n,PTE_W)) {f->rax=(uint64_t)-14;break;}
        for(unsigned i=0;i<n;++i) ((char *)(uintptr_t)f->rdi)[i]=cwd[i];
        f->rax=n;break;
    }
    case P9_SYS_DUP: case P9_SYS_DUP2: {
        unsigned id=descriptor(f->rdi);uint64_t fd=f->rax==P9_SYS_DUP?slot():f->rsi;
        if(!id || fd>=DESC_MAX) {f->rax=(uint64_t)(id && f->rax==P9_SYS_DUP?-24:-9);break;}desc[fd]=id;f->rax=fd;break;
    }
    case P9_SYS_CLOSE:
    case P9_SYS_LSEEK:
    case P9_SYS_FSTAT:
    case P9_SYS_READDIR: {
        unsigned id=descriptor(f->rdi);
        if(!id) {f->rax=(uint64_t)-9;break;}
        if(f->rax==P9_SYS_CLOSE) {desc[f->rdi]=0;f->rax=0;break;}
        if(id<4 || id>=PIPE_BASE) {
            if(f->rax==P9_SYS_FSTAT) {if(!user_access(f->rsi,sizeof(struct p9_stat),PTE_W)) {f->rax=(uint64_t)-14;break;} *(struct p9_stat *)(uintptr_t)f->rsi=(struct p9_stat){0,(is_socket(id)&&!sockets[id-SOCK_BASE].tty_role?0140000:id>=PIPE_BASE && id<DEV_BASE?0010000:0020000)|0600,0};f->rax=0;break;}
            f->rax=(uint64_t)-29;break;
        }
        unsigned fd=id-4;struct fsnode *n=&files[fd].node;
        if(!files[fd].devdir && !fs_inode(&rootfs,n->ino,n)){f->rax=(uint64_t)-5;break;}
        if(f->rax==P9_SYS_LSEEK) {
            if(f->rdx>2 || (n->mode&FS_TYPE)!=FS_REG){f->rax=(uint64_t)-22;break;}
            uint64_t base=f->rdx==1?files[fd].offset:f->rdx==2?n->size:0,at;
            if((int64_t)f->rsi<0){uint64_t d=0-f->rsi;if(d>base){f->rax=(uint64_t)-22;break;}at=base-d;}
            else {if(f->rsi>UINT64_MAX-base){f->rax=(uint64_t)-22;break;}at=base+f->rsi;}
            if(at>n->size || at>INT64_MAX){f->rax=(uint64_t)-22;break;}
            files[fd].offset=at;f->rax=at;break;
        }
        if(f->rax==P9_SYS_FSTAT) {
            if(!user_access(f->rsi,sizeof(struct p9_stat),PTE_W)) {f->rax=(uint64_t)-14;break;}
            struct p9_stat st={n->size,n->mode,n->ino};
            *(struct p9_stat *)(uintptr_t)f->rsi=st;f->rax=0;break;
        }
        if(!user_access(f->rsi,sizeof(struct p9_dirent),PTE_W)) {f->rax=(uint64_t)-14;break;}
        struct fsdent dent;int result;
        if(files[fd].devdir)result=devfs_next(&files[fd].offset,&dent);
        else result=fs_next(&rootfs,n,&files[fd].offset,&dent);
        if(result==1) {
            struct p9_dirent *out=(struct p9_dirent *)(uintptr_t)f->rsi;out->ino=dent.ino;
            unsigned i=0;for(;dent.name[i];++i) out->name[i]=dent.name[i];for(;i<sizeof(out->name);++i) out->name[i]=0;
        }
        f->rax=result<0?(uint64_t)-5:(uint64_t)result;break;
    }
    case P9_SYS_READ:
        if(!descriptor(f->rdi) || (descriptor(f->rdi)>1 && descriptor(f->rdi)<4) || (descriptor(f->rdi)>=PIPE_BASE && descriptor(f->rdi)<DEV_BASE && (descriptor(f->rdi)-PIPE_BASE)%2)) {f->rax=(uint64_t)-9;break;}
        if(f->rdx>1024) {f->rax=(uint64_t)-22;break;}
        if(!user_access(f->rsi,f->rdx,PTE_W)) {f->rax=(uint64_t)-14;break;}
        if(!f->rdx) {f->rax=0;break;}
        unsigned id=descriptor(f->rdi);
        if(is_socket(id)){socket_gc();struct local_socket *s=&sockets[id-SOCK_BASE];if(s->state!=SOCK_CONNECTED){f->rax=(uint64_t)-107;break;}
            if(s->tty_role==2){if(tty_ready(&s->tty)){f->rax=tty_read(&s->tty,(uint8_t *)(uintptr_t)f->rsi,(size_t)f->rdx);break;}if(!s->peer||(!(s->tty.attr.c_lflag&ICANON)&&!s->tty.attr.c_cc[VMIN])){f->rax=0;break;}if(s->nonblock){f->rax=(uint64_t)-11;break;}return defer(f,1);}
            unsigned n=s->count;if(!n){if(!s->peer){f->rax=0;break;}if(s->nonblock){f->rax=(uint64_t)-11;break;}return defer(f,1);}if(n>f->rdx)n=(unsigned)f->rdx;
            for(unsigned i=0;i<n;++i)((uint8_t *)(uintptr_t)f->rsi)[i]=s->data[(s->head+i)%SOCK_CAP];
            s->head=(s->head+n)%SOCK_CAP;s->count-=n;f->rax=n;break;}
        if(id>=DEV_BASE && dev_mode(id)==1){f->rax=(uint64_t)-9;break;}
        if(dev_kind(id)==DEV_NULL){f->rax=0;break;}
        if(dev_kind(id)==DEV_ZERO){for(unsigned i=0;i<f->rdx;++i)((uint8_t *)(uintptr_t)f->rsi)[i]=0;f->rax=f->rdx;break;}
        if(id>=PIPE_BASE && id<DEV_BASE){
            struct pipebuf *b=&pipes[(id-PIPE_BASE)/2];unsigned n=b->count;
            if(!n){if(!busy(id+1)){f->rax=0;break;}return defer(f,1);}
            if(n>f->rdx)n=(unsigned)f->rdx;
            for(unsigned i=0;i<n;++i)((uint8_t *)(uintptr_t)f->rsi)[i]=b->data[(b->head+i)%sizeof(b->data)];
            b->head=(b->head+n)%sizeof(b->data);b->count-=n;f->rax=n;break;
        }
        if(id==1 || dev_kind(id)==DEV_TTY) {
            if(!scheduling){*(uint8_t *)(uintptr_t)f->rsi=(uint8_t)console_getchar();f->rax=1;break;}
            if(!console_tty.count&&!console_tty.eof)console_feed();
            if(!tty_ready(&console_tty) && ((console_tty.attr.c_lflag&ICANON)||console_tty.attr.c_cc[VMIN]))return defer(f,1);
            f->rax=tty_read(&console_tty,(uint8_t *)(uintptr_t)f->rsi,(size_t)f->rdx);break;
        }
        {
            unsigned fd=descriptor(f->rdi)-4;struct fsnode *n=&files[fd].node;
            if(files[fd].access==1){f->rax=(uint64_t)-9;break;}
            if(!files[fd].devdir && !fs_inode(&rootfs,n->ino,n)){f->rax=(uint64_t)-5;break;}
            if((n->mode&FS_TYPE)!=FS_REG) {f->rax=(uint64_t)-21;break;}
            uint64_t count=files[fd].offset<n->size?n->size-files[fd].offset:0;if(!count){f->rax=0;break;}if(count>f->rdx) count=f->rdx;
            if(!fs_read(&rootfs,n,files[fd].offset,(void *)(uintptr_t)f->rsi,(size_t)count)) {f->rax=(uint64_t)-5;break;}
            files[fd].offset+=count;f->rax=count;break;
        }
    case P9_SYS_UPTIME: f->rax=clock_ns();break;
    case P9_SYS_MEMINFO: {
        struct p9_meminfo m={current_pmm->total,current_pmm->available};
        if(!user_access(f->rdi,sizeof(m),PTE_W)) {f->rax=(uint64_t)-14;break;}
        for(size_t i=0;i<sizeof(m);++i) ((uint8_t *)(uintptr_t)f->rdi)[i]=((const uint8_t *)&m)[i];
        f->rax=0;break;
    }
    case P9_SYS_ISATTY: {unsigned id=descriptor(f->rdi);f->rax=id?(id<4 || dev_kind(id)==DEV_TTY || (is_socket(id)&&sockets[id-SOCK_BASE].tty_role)):(uint64_t)-9;break;}
    case P9_SYS_BOOTMODE: f->rax=boot_mode;break;
    default: f->rax=(uint64_t)-38;break;
    }
    return 0;
}
int user_fault(const uint64_t *f) {
    if(!active || (f[3]&3)!=3 || f[0]==2 || f[0]==8 || f[0]==18) return 0;
    fault_vector=(unsigned)f[0];exited=0;return 1;
}
int user_test(struct pmm *p,uint32_t flags) {
    if(!(flags&P9_BOOT_NX)) {klog("user: NX required; skipping ring 3");return 1;}
    struct user_image im;
    if(!elf_user_parse(user_elf_start,(uintptr_t)user_elf_end-(uintptr_t)user_elf_start,&im)) return 0;
    vm_guard((uintptr_t)syscall_stack);
    tss_set_rsp0((uintptr_t)(syscall_stack+sizeof(syscall_stack)));
    klog("user: ELF64 executable, %u load segments, separate address space",im.count);
    uint64_t before=p->available;
    for(unsigned mode=0;mode<2;++mode) {
        if(!prepare(p,&im,user_elf_start)) {cleanup(p);return 0;}
        if(leaves[(USER_LIMIT-USER_BASE)/PAGE_SIZE]) {cleanup(p);return 0;}
        init_files();current_pmm=p;current_pid=1;active=1;exited=0;status=255;fault_vector=255;
        /* no FPU context yet: trap any user FPU/SIMD instruction */
        uint64_t cr0;__asm__ volatile("mov %%cr0,%0":"=r"(cr0));
        uint64_t ts=cr0|8;__asm__ volatile("mov %0,%%cr0"::"r"(ts):"memory");
        user_enter(im.entry,USER_TOP,(uintptr_t)user_tables[0],mode);
        __asm__ volatile("mov %0,%%cr0"::"r"(cr0):"memory");
        active=0;
        if(!cleanup(p) || p->available!=before) return 0;
        if(!mode) {
            if(!exited || status || fault_vector!=255) return 0;
            klog("user: ring 3, write, getpid, exit, errno, BSS and stack passed");
        } else {
            if(exited || fault_vector!=6) return 0;
            klog("user: invalid instruction terminated process; kernel resumed");
        }
    }
    klog("user: address space destroyed; all physical pages released");return 1;
}

/* bounded staging mapping, never executable or visible to ring 3 */
#define IMAGE_VA (VM_BASE+0x2000000)
#define IMAGE_PAGES 256u
static int disk_prepare(struct pmm *p,const char *path,struct user_image *im) {
    struct fsnode n;if(!fs_lookup(&rootfs,path,&n) || (n.mode&FS_TYPE)!=FS_REG || !(n.mode&0111) || !n.size || n.size>IMAGE_PAGES*PAGE_SIZE) return 0;
    uint64_t pages[IMAGE_PAGES];unsigned count=0;int ok=0;
    while(count<(n.size+PAGE_SIZE-1)/PAGE_SIZE) {uint64_t pa=pmm_alloc(p,0,UINT64_MAX);if(!pa) goto done;if(!vm_map(IMAGE_VA+count*PAGE_SIZE,pa,VM_WRITE)) {pmm_free(p,pa);goto done;}pages[count++]=pa;}
    if(fs_read(&rootfs,&n,0,(void *)(uintptr_t)IMAGE_VA,n.size) && elf_user_parse((void *)(uintptr_t)IMAGE_VA,n.size,im)) ok=prepare(p,im,(void *)(uintptr_t)IMAGE_VA);
 done:
    while(count) {--count;if(!vm_unmap(IMAGE_VA+count*PAGE_SIZE) || !pmm_free(p,pages[count])) halt();}return ok;
}
static uint64_t start_stack(void) {
    uint64_t pa=leaves[USER_VPAGES-1]&UINT64_C(0x000ffffffffff000);
    if(!vm_map(VM_BASE,pa,VM_WRITE)) return 0;
    uint8_t *b=(uint8_t *)(uintptr_t)VM_BASE;unsigned pos=4096;uint64_t av[16],ev[8];
    for(unsigned group=0;group<2;++group) {unsigned n=group?request.envc:request.argc;for(unsigned i=0;i<n;++i) {const char *s=group?request.env[i]:request.args[i];unsigned len=0;while(s[len]) ++len;++len;pos-=len;for(unsigned j=0;j<len;++j)b[pos+j]=s[j];(group?ev:av)[i]=USER_TOP-4096+pos;}}
    unsigned words=1+request.argc+1+request.envc+1+2;pos=(pos-words*8)&~15u;uint64_t *v=(uint64_t *)(void *)(b+pos);*v++=request.argc;for(unsigned i=0;i<request.argc;++i)*v++=av[i];*v++=0;for(unsigned i=0;i<request.envc;++i)*v++=ev[i];*v++=0;*v++=0;*v=0;
    if(!vm_unmap(VM_BASE)) halt();
    return USER_TOP-4096+pos;
}
/* private user pages are detached only after returning to the kernel cr3 */
static void save_process(struct process *s) {
    s->n=0;s->brk=current_brk;s->pid=current_pid;s->ppid=ppid;
    for(unsigned i=0;i<USER_VPAGES;++i)if(leaves[i]){
        if(s->n==USER_PAGE_MAX)halt();
        s->slot[s->n]=i;s->leaf[s->n++]=leaves[i];
    }
    if(s->n!=nowned)halt();
    for(unsigned i=0;i<s->n;++i)s->owned[i]=leaves[s->slot[i]]&UINT64_C(0x000ffffffffff000);
    for(unsigned i=0;i<DESC_MAX;++i)s->desc[i]=desc[i];
    for(unsigned i=0;i<256;++i)s->cwd[i]=cwd[i];
    nowned=0;clear_tables();
}
static void load_process(struct process *s) {
    clear_tables();
    const uint64_t *root=(const uint64_t *)0x90000,*pdpt=(const uint64_t *)0x91000;
    for(unsigned i=1;i<512;++i)user_tables[0][i]=root[i];
    user_tables[0][0]=(uintptr_t)user_tables[1]|7;
    for(unsigned i=0;i<512;++i)user_tables[1][i]=pdpt[i]&~UINT64_C(4);
    user_tables[1][1]=(uintptr_t)user_tables[2]|7;for(unsigned i=0;i<USER_PT_COUNT;++i)user_tables[2][i]=leaf_phys[i]|7;
    for(unsigned i=0;i<s->n;++i){leaves[s->slot[i]]=s->leaf[i];owned[i]=s->owned[i];}
    nowned=s->n;current_brk=s->brk;current_pid=s->pid;ppid=s->ppid;
    for(unsigned i=0;i<DESC_MAX;++i)desc[i]=s->desc[i];
    for(unsigned i=0;i<256;++i)cwd[i]=s->cwd[i];
}
static void release_saved(struct pmm *p,struct process *s) {while(s->n)if(!pmm_free(p,s->owned[--s->n]))halt();}
static int clone_pages(struct pmm *p,struct process *dst,const struct process *src) {
    dst->n=0;
    for(unsigned i=0;i<src->n;++i){
        uint64_t pa=pmm_alloc(p,0,UINT64_MAX);if(!pa)goto fail;
        if(!vm_map(VM_BASE,src->owned[i],0)){pmm_free(p,pa);goto fail;}
        if(!vm_map(VM_BASE+PAGE_SIZE,pa,VM_WRITE)){vm_unmap(VM_BASE);pmm_free(p,pa);goto fail;}
        for(unsigned j=0;j<PAGE_SIZE;++j)((volatile uint8_t *)(uintptr_t)(VM_BASE+PAGE_SIZE))[j]=((const volatile uint8_t *)(uintptr_t)VM_BASE)[j];
        if(!vm_unmap(VM_BASE+PAGE_SIZE)||!vm_unmap(VM_BASE))halt();
        dst->slot[i]=src->slot[i];dst->owned[i]=pa;dst->leaf[i]=(src->leaf[i]&~UINT64_C(0x000ffffffffff000))|pa;++dst->n;
    }
    return 1;
 fail:release_saved(p,dst);return 0;
}
static void new_frame(struct process *s,uint64_t entry,uint64_t sp) {
    for(unsigned i=0;i<sizeof(s->fp);++i)s->fp[i]=0;
    s->execed=1;s->polling=0;s->fp[0]=0x7f;s->fp[1]=3;s->fp[24]=0x80;s->fp[25]=0x1f;
    s->frame=(struct syscall_frame){0};s->frame.rip=entry;s->frame.rsp=sp;s->frame.cs=0x3b;s->frame.ss=0x33;s->frame.rflags=0x202;
}
static void wake_parents(void) {
    for(unsigned i=1;i<P9_PROC_MAX;++i)if(procs[i].state!=FREE){
        unsigned parent=0;for(unsigned j=0;j<P9_PROC_MAX;++j)if(procs[j].state!=FREE && procs[j].state!=ZOMBIE && procs[j].pid==procs[i].ppid){parent=1;break;}
        if(!parent)procs[i].ppid=1;
    }
    for(unsigned i=0;i<P9_PROC_MAX;++i)if(procs[i].state==ZOMBIE){
        unsigned parent=P9_PROC_MAX;
        for(unsigned j=0;j<P9_PROC_MAX;++j)if(procs[j].state!=FREE && procs[j].state!=ZOMBIE && procs[j].pid==procs[i].ppid){parent=j;break;}
        if(parent==P9_PROC_MAX){procs[i].state=FREE;continue;}
        if(procs[parent].state==WAIT_RUN && procs[parent].wait_child==procs[i].pid){
            unsigned r=procs[i].result;procs[parent].frame.rax=(r&255)?128+(r&255):r>>8;
            procs[parent].state=READY;procs[i].state=FREE;
        }
    }
}
int user_shell(struct pmm *p,uint32_t flags,uint32_t mode) {
    if(!(flags&P9_BOOT_NX)){klog("user: NX required; shell skipped");return 1;}
    struct user_image im;uint64_t before=p->available;int disk=disk_prepare(p,"/sbin/init",&im);
    if(!disk){if(!cleanup(p)||!elf_user_parse(shell_elf_start,(uintptr_t)shell_elf_end-(uintptr_t)shell_elf_start,&im)||!prepare(p,&im,shell_elf_start)){cleanup(p);return 0;}}
    request.argc=1;request.envc=0;request.args[0][0]='i';request.args[0][1]='n';request.args[0][2]='i';request.args[0][3]='t';request.args[0][4]=0;
    uint64_t sp=start_stack();if(!sp){cleanup(p);return 0;}
    tty_init(&console_tty,0);struct p9_fbinfo fi;if(fb_info(&fi))console_tty.win=(struct winsize){fi.height/20,fi.width/10,fi.width,fi.height};console_pending=-1;
    init_files();current_slot=0;next_pid=2;request.pending=0;current_pmm=p;current_pid=1;ppid=0;boot_mode=mode;active=1;scheduling=1;
    procs[0].pgid=procs[0].sid=1;save_process(&procs[0]);new_frame(&procs[0],im.entry,sp);procs[0].state=READY;
    uint64_t cr0,cr4;unsigned a=1,b,c,d;
    __asm__ volatile("cpuid":"+a"(a),"=b"(b),"=c"(c),"=d"(d));
    unsigned fpu=(d&((1u<<0)|(1u<<24)|(1u<<25)|(1u<<26)))==((1u<<0)|(1u<<24)|(1u<<25)|(1u<<26));
    __asm__ volatile("mov %%cr0,%0; mov %%cr4,%1":"=r"(cr0),"=r"(cr4));
    if(fpu){uint64_t v=(cr0&~UINT64_C(12))|2;__asm__ volatile("mov %0,%%cr0; mov %1,%%cr4"::"r"(v),"r"(cr4|0x600):"memory");klog("user: x87 and SSE2 context enabled");}
    else __asm__ volatile("mov %0,%%cr0"::"r"(cr0|8):"memory");
    scheduler_timer_start();klog("user: starting %s (pid 1)",disk?"/sbin/init":"recovery shell");
    int good=1;
    for(;;){
        unsigned chosen=P9_PROC_MAX;
        for(unsigned i=1;i<=P9_PROC_MAX;++i){unsigned j=(current_slot+i)%P9_PROC_MAX;if(procs[j].state==READY){chosen=j;break;}}
        if(chosen==P9_PROC_MAX)break;
        current_slot=chosen;struct process *cur=&procs[chosen];load_process(cur);cur->state=RUNNING;exited=0;status=255;fault_vector=255;termination_signal=0;request.pending=REQ_NONE;
        if(fpu)__asm__ volatile("fxrstor64 %0"::"m"(cur->fp):"memory");
        user_resume(&cur->frame,(uintptr_t)user_tables[0]);
        if(fpu)__asm__ volatile("fxsave64 %0":"=m"(cur->fp)::"memory");
        unsigned op=request.pending;
        if(!op){display_drop(current_pid);if(!cleanup(p))halt();close_files();cur->n=0;cur->result=exited?status<<8:termination_signal?termination_signal:fault_vector==6?4:fault_vector==0?8:11;cur->state=ZOMBIE;if(cur->pid==1 && cur->result)good=0;}
        else {
            save_process(cur);cur->state=READY;
            if(op==REQ_FORK || op==REQ_RUN){
                unsigned j=empty_proc();if(j==P9_PROC_MAX){cur->frame.rax=(uint64_t)-11;goto dispatch;}
                struct process *child=&procs[j];for(unsigned k=0;k<sizeof(*child);++k)((volatile uint8_t *)child)[k]=((const uint8_t *)cur)[k];child->pid=next_pid++;child->ppid=cur->pid;child->n=0;child->state=READY;child->execed=0;
                if(op==REQ_FORK){
                    if(!clone_pages(p,child,cur)){child->state=FREE;cur->frame.rax=(uint64_t)-12;goto dispatch;}
                    child->frame.rax=0;cur->frame.rax=child->pid;
                }else{
                    struct user_image ci;uint64_t csp=0;
                    if(disk_prepare(p,request.path,&ci))csp=start_stack();
                    if(!csp){if(!cleanup(p))halt();child->state=FREE;cur->frame.rax=(uint64_t)-8;goto dispatch;}
                    current_pid=child->pid;ppid=child->ppid;save_process(child);new_frame(child,ci.entry,csp);
                    cur->state=WAIT_RUN;cur->wait_child=child->pid;
                }
            }else if(op==REQ_EXEC){
                struct user_image ci;uint64_t csp=0;
                if(disk_prepare(p,request.path,&ci))csp=start_stack();
                if(!csp){if(!cleanup(p))halt();cur->frame.rax=(uint64_t)-8;}
                else {display_drop(cur->pid);release_saved(p,cur);save_process(cur);new_frame(cur,ci.entry,csp);}
            }
        }
 dispatch:
        wake_parents();
        if(procs[0].state==ZOMBIE || procs[0].state==FREE)break;
    }
    scheduler_timer_stop();scheduling=0;active=0;close_files();
    for(unsigned i=0;i<P9_PROC_MAX;++i)if(procs[i].state!=FREE){display_drop(procs[i].pid);release_saved(p,&procs[i]);procs[i].state=FREE;}
    __asm__ volatile("mov %0,%%cr0"::"r"(cr0):"memory");
    __asm__ volatile("mov %0,%%cr4"::"r"(cr4):"memory");
    if(p->available!=before)return 0;
    klog("user: init exited; all physical pages released");return good;
}
