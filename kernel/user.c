/* SPDX-License-Identifier: ISC */
#include "p9.h"
#include "kmsg.h"
#include "user.h"
#include "syscall.h"
#include "storage.h"
#include "ramdisk.h"
#include "devfs.h"
#include "mount.h"
#include "fb.h"
#include "input.h"
#include "ttyline.h"
#include "p9signal.h"
#define NX (UINT64_C(1)<<63)
#define PTE_U 4u
#define PTE_P 1u
#define PTE_W 2u
static uint64_t user_tables[3][512] __attribute__((aligned(4096)));
/* leave one guard page below a 64 kib syscall stack */
static unsigned char syscall_stack[17*PAGE_SIZE] __attribute__((aligned(4096)));
static unsigned *owned; /* virtual page slots in the selected bank */
static uint64_t *leaves;
static unsigned current_bank,scratch_bank;
static void select_bank(unsigned);
static void install_tables(void);
static uint64_t current_brk;
static unsigned nowned,active,exited,status,fault_vector,termination_signal;
extern const uint8_t user_elf_start[],user_elf_end[],shell_elf_start[],shell_elf_end[];
static struct pmm *current_pmm;
static unsigned current_pid,boot_mode;
#define FD_MAX 48u
#define PIPE_MAX 16u
#define PIPE_BASE (FD_MAX+4u)
#define DEV_BASE (PIPE_BASE+2u*PIPE_MAX)
#define DEV_NULL DEV_BASE
#define DEV_ZERO (DEV_BASE+3u)
#define DEV_TTY (DEV_BASE+6u)
#define SOCK_BASE (DEV_BASE+9u)
#define SOCK_MAX 120u
_Static_assert(SOCK_BASE+SOCK_MAX<=256u,"descriptor object IDs fit in unsigned char");
#define SOCK_QUEUE 8u
#define SOCK_CAP 8192u
enum { SOCK_FREE,SOCK_IDLE,SOCK_BOUND,SOCK_LISTEN,SOCK_CONNECTED };
struct local_socket {unsigned state,peer,head,count,nonblock,backlog,npending,tty_role,pending[SOCK_QUEUE];struct ttyline tty;char path[108];uint8_t data[SOCK_CAP];};
static struct local_socket *sockets;
static struct ttyline console_tty;
static int console_pending=-1;
static int is_socket(unsigned id){return id>=SOCK_BASE && id<SOCK_BASE+SOCK_MAX;}
static unsigned dev_kind(unsigned id){return id>=DEV_BASE && id<SOCK_BASE?DEV_BASE+((id-DEV_BASE)/3)*3:0;}
static unsigned dev_mode(unsigned id){return (id-DEV_BASE)%3;}
#define DESC_MAX 32u
struct openfile {struct fsnode node;uint64_t offset;unsigned devdir,access,append,tmp,lock;struct volume disk;struct filesystem *fs;};
static struct openfile files[FD_MAX];
static struct vfs_namespace ns={.root=&rootfs};
extern int power_is_qemu(void);
static int raw_writable(const struct volume *v){return storage_raw_writable(v)&&!vfs_disk_busy(&ns,v->dev);}
static int namespace_lookup(const char *path,struct fsnode *n){const char *rel;struct filesystem *f=vfs_select(&ns,path,&rel);return fs_lookup(f,rel,n);}
static int namespace_resolve(const char *path,int follow,struct filesystem **f,struct fsnode *n){return vfs_resolve(&ns,path,follow,f,n);}
static unsigned char desc[DESC_MAX],dflags[DESC_MAX];
static unsigned next_pid,ppid,current_slot,scheduling;
static struct p9_stat node_stat(const struct fsnode *n){return (struct p9_stat){.size=n->size,.mode=n->mode,.ino=n->ino,.uid=n->uid,.gid=n->gid,.nlink=n->nlink,.dev=1,.blocks=n->blocks,.atime=n->atime,.ansec=n->ansec,.mtime=n->mtime,.mnsec=n->mnsec,.ctime=n->ctime,.cnsec=n->cnsec};}
static struct pipebuf {unsigned head,count;uint8_t data[512];} pipes[PIPE_MAX];
static char cwd[256]="/";
static void close_files(void) {for(unsigned i=0;i<DESC_MAX;++i)desc[i]=dflags[i]=0;}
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
        if(*path) {struct fsnode node;out[n]=0;if(!namespace_lookup(out,&node) || (node.mode&FS_TYPE)!=FS_DIR) return 0;}
    }
    out[n]=0;return 1;
}

static int read_path(const char *raw,char *path){unsigned n=0;if(!*raw)return 0;if(*raw!='/'){while(cwd[n]){path[n]=cwd[n];++n;}if(n>1)path[n++]='/';}while(*raw){if(n>=255)return 0;path[n++]=*raw++;}path[n]=0;return 1;}
extern void user_enter(uint64_t,uint64_t,uint64_t,uint64_t);
static void copy_page(void *dst,const void *src,size_t n) {
    size_t q=n/8;__asm__ volatile("cld; rep movsq":"+D"(dst),"+S"(src),"+c"(q)::"memory");
    q=n%8;__asm__ volatile("rep movsb":"+D"(dst),"+S"(src),"+c"(q)::"memory");
}
static void zero_page(void *dst,size_t n) {
    size_t q=n/8;__asm__ volatile("cld; rep stosq":"+D"(dst),"+c"(q):"a"(0):"memory");
    q=n%8;__asm__ volatile("rep stosb":"+D"(dst),"+c"(q):"a"(0):"memory");
}
static int load_page(struct pmm *p,uint64_t va,const uint8_t *src,size_t n,unsigned flags) {
    unsigned slot=(unsigned)((va-USER_BASE)/PAGE_SIZE);
    if(slot>=USER_VPAGES || n>PAGE_SIZE || nowned>=USER_PAGE_MAX || leaves[slot]) return 0;
    uint64_t pa=pmm_alloc(p,0,UINT64_MAX);if(!pa) return 0;
    if(!vm_map(VM_BASE,pa,VM_WRITE)) {pmm_free(p,pa);return 0;}
    uint8_t *dst=(uint8_t *)(uintptr_t)VM_BASE;
    if(n)copy_page(dst,src,n);
    zero_page(dst+n,PAGE_SIZE-n);
    if(!vm_unmap(VM_BASE)) halt();
    owned[nowned++]=slot;
    leaves[slot]=pa|PTE_P|PTE_U|((flags&2)?PTE_W:0)|((flags&1)?0:NX);
    return 1;
}
static int cleanup(struct pmm *p) {
    int ok=1;
    while(nowned){unsigned i=owned[--nowned];uint64_t pa=leaves[i]&UINT64_C(0x000ffffffffff000);leaves[i]=0;if(!pmm_free(p,pa))ok=0;}
    return ok;
}
static int prepare(struct pmm *p,const struct user_image *im,const uint8_t *image) {
    if(nowned)halt();
    select_bank(scratch_bank);current_brk=USER_BRK_BASE;install_tables();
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
static int user_exec(uint64_t va){return user_access(va,1,0) && !(leaves[(va-USER_BASE)/PAGE_SIZE]&NX);}
static int copystr(uint64_t va,char *out,unsigned cap) {for(unsigned i=0;i<cap;++i) {if(!user_access(va+i,1,0)) return 0;out[i]=*(const char *)(uintptr_t)(va+i);if(!out[i]) return 1;}return 0;}
struct syscall_frame {uint64_t r15,r14,r13,r12,r11,r10,r9,r8,rbp,rdi,rsi,rdx,rcx,rbx,rax,rip,cs,rflags,rsp,ss;};
_Static_assert(offsetof(struct syscall_frame,cs)==128 && sizeof(struct syscall_frame)==160,"syscall ABI");
enum { FREE, READY, RUNNING, ZOMBIE, WAIT_RUN, STOPPED };
enum { REQ_NONE, REQ_RUN, REQ_FORK, REQ_EXEC, REQ_YIELD };
struct process {
    struct syscall_frame frame;
    _Alignas(16) uint8_t fp[512];
    unsigned bank,n,pid,ppid,state,result,wait_child,pgid,sid,execed;
    uint64_t brk,poll_deadline,run_ns,child_ns;unsigned polling;
    struct p9_sigaction actions[NSIG];
    uint32_t sigmask,pending,oldmask,suspend_mask;unsigned suspended;
    uint64_t alarm_deadline,interrupted_deadline;unsigned interrupted_polling;
    unsigned in_handler,retrying,stop_report,cont_report,stop_sig,notified,stopped_from,umask;
    struct syscall_frame interrupted;
    _Alignas(16) uint8_t interrupted_fp[512];
    unsigned char desc[DESC_MAX],dflags[DESC_MAX];
    char cwd[256];
};
static struct process *procs;
/* BSP-owned, supervisor-only workspace backed by physical allocator pages. */
#define WORK_VA (VM_BASE+0x8000000)
/* Each process has its own persistent leaf tables. One extra bank stages exec.
 * Only the shared supervisor-owned upper tables are changed on dispatch. */
#define BANKS (P9_PROC_MAX+1u)
#define BANK_PTES (BANKS*USER_PT_COUNT*PAGE_SIZE)
#define BANK_SLOTS (BANKS*USER_PAGE_MAX*sizeof(unsigned))
#define WORK_BYTES (BANK_PTES+BANK_SLOTS+P9_PROC_MAX*sizeof(struct process)+SOCK_MAX*sizeof(struct local_socket))
#define WORK_PAGES ((WORK_BYTES+PAGE_SIZE-1)/PAGE_SIZE)
_Static_assert(WORK_PAGES*PAGE_SIZE<=0x1000000,"workspace must fit reserved arena");
static uint64_t work_pages[WORK_PAGES];
static unsigned work_count;
static uint64_t *bank_leaves(unsigned bank){return (void *)(uintptr_t)(WORK_VA+(uint64_t)bank*USER_PT_COUNT*PAGE_SIZE);}
static unsigned *bank_slots(unsigned bank){return (void *)(uintptr_t)(WORK_VA+BANK_PTES+(uint64_t)bank*USER_PAGE_MAX*sizeof(unsigned));}
static void select_bank(unsigned bank){current_bank=bank;leaves=bank_leaves(bank);owned=bank_slots(bank);}
static void install_tables(void){
    const uint64_t *root=(const uint64_t *)0x90000,*pdpt=(const uint64_t *)0x91000;
    copy_page(user_tables[0],root,PAGE_SIZE);user_tables[0][0]=(uintptr_t)user_tables[1]|7;
    for(unsigned i=0;i<512;++i)user_tables[1][i]=pdpt[i]&~UINT64_C(4);
    user_tables[1][1]=(uintptr_t)user_tables[2]|7;
    for(unsigned i=0;i<USER_PT_COUNT;++i)user_tables[2][i]=work_pages[current_bank*USER_PT_COUNT+i]|7;
}
void user_workspace_free(struct pmm *p){
    while(work_count){--work_count;if(!vm_unmap(WORK_VA+work_count*PAGE_SIZE)||!pmm_free(p,work_pages[work_count]))halt();}
    leaves=0;owned=0;procs=0;sockets=0;
}
int user_workspace_init(struct pmm *p){
    while(work_count<WORK_PAGES){uint64_t pa=pmm_alloc(p,0,UINT64_MAX);if(!pa)goto fail;
        uint64_t va=WORK_VA+work_count*PAGE_SIZE;
        if(!vm_map(va,pa,VM_WRITE)){pmm_free(p,pa);goto fail;}
        work_pages[work_count++]=pa;zero_page((void *)(uintptr_t)va,PAGE_SIZE);
    }
    procs=(void *)(uintptr_t)(WORK_VA+BANK_PTES+BANK_SLOTS);sockets=(void *)(procs+P9_PROC_MAX);
    for(unsigned i=0;i<P9_PROC_MAX;++i)procs[i].bank=i;
    scratch_bank=P9_PROC_MAX;select_bank(scratch_bank);
    return 1;
 fail:user_workspace_free(p);return 0;
}
static int busy(unsigned id) {
    for(unsigned i=0;i<DESC_MAX;++i) if(desc[i]==id) return 1;
    for(unsigned d=0;d<P9_PROC_MAX;++d) if(d!=current_slot && procs[d].state!=FREE && procs[d].state!=ZOMBIE)
        for(unsigned i=0;i<DESC_MAX;++i) if(procs[d].desc[i]==id) return 1;
    return 0;
}
static int raw_conflict(const struct blockdev *disk,unsigned write) {
    for(unsigned i=0;i<FD_MAX;++i)if(files[i].disk.dev==disk && busy(i+4) && (write || files[i].access))return 1;
    return 0;
}
static int raw_busy(void) {
    for(unsigned i=0;i<FD_MAX;++i)if(files[i].disk.dev && busy(i+4))return 1;
    return 0;
}
static int mount_cwd_busy(const char *path){
    if(vfs_prefix(path,cwd))return 1;
    for(unsigned i=0;i<P9_PROC_MAX;++i)if(i!=current_slot && procs[i].state!=FREE && procs[i].state!=ZOMBIE && vfs_prefix(path,procs[i].cwd))return 1;
    return 0;
}
static int mount_open_busy(const struct filesystem *f){
    for(unsigned i=0;i<FD_MAX;++i)if(files[i].fs==f && busy(i+4))return 1;
    return 0;
}
static int any_secondary_mount(void){for(unsigned i=0;i<VFS_MOUNTS;++i)if(ns.mounts[i].fs.type)return 1;return 0;}
static int live(const struct process *p){return p->state!=FREE && p->state!=ZOMBIE;}
static void queue_signal(struct process *p,unsigned sig){
    if(!live(p) || !sig || sig>=NSIG)return;
    if(sig==SIGCONT){p->pending&=~(P9_SIGBIT(SIGSTOP)|P9_SIGBIT(SIGTSTP)|P9_SIGBIT(SIGTTIN)|P9_SIGBIT(SIGTTOU));
        if(p->state==STOPPED){p->state=p->stopped_from==WAIT_RUN?WAIT_RUN:READY;p->cont_report=1;p->stop_report=0;}}
    if(sig==SIGSTOP||sig==SIGTSTP||sig==SIGTTIN||sig==SIGTTOU)p->pending&=~P9_SIGBIT(SIGCONT);
    if(p->actions[sig].handler!=1 || sig==SIGKILL||sig==SIGSTOP)p->pending|=P9_SIGBIT(sig);
    if(sig==SIGKILL && (p->state==STOPPED||p->state==WAIT_RUN))p->state=READY;
}
static void signal_group(unsigned sid,unsigned pg,unsigned sig){
    if(!pg)return;
    for(unsigned i=0;i<P9_PROC_MAX;++i)if(live(&procs[i]) && procs[i].sid==sid && procs[i].pgid==pg && procs[i].pid!=1)queue_signal(&procs[i],sig);
}
static void notify_child(struct process *p,int stopped){
    for(unsigned i=0;i<P9_PROC_MAX;++i)if(live(&procs[i]) && procs[i].pid==p->ppid && (!stopped||!(procs[i].actions[SIGCHLD].flags&SA_NOCLDSTOP)))queue_signal(&procs[i],SIGCHLD);
}
static int tty_signal(struct ttyline *t,uint8_t c){
    if(!(t->attr.c_lflag&ISIG)||!t->fg)return 0;
    unsigned sig=c && c==t->attr.c_cc[VINTR]?SIGINT:c && c==t->attr.c_cc[VQUIT]?SIGQUIT:c && c==t->attr.c_cc[VSUSP]?SIGTSTP:0;
    if(!sig)return 0;
    tty_flush(t);signal_group(t->sid,t->fg,sig);return 1;
}
/* In-memory local stream namespace; descriptors retain endpoints across fork/dup. */
static void socket_refs(unsigned char refs[SOCK_MAX]) {
    for(unsigned i=0;i<SOCK_MAX;++i)refs[i]=0;
    for(unsigned i=0;i<DESC_MAX;++i)if(is_socket(desc[i]))refs[desc[i]-SOCK_BASE]=1;
    for(unsigned p=0;p<P9_PROC_MAX;++p)if(p!=current_slot&&procs[p].state!=FREE&&procs[p].state!=ZOMBIE)
        for(unsigned i=0;i<DESC_MAX;++i){unsigned id=procs[p].desc[i];if(is_socket(id))refs[id-SOCK_BASE]=1;}
    for(unsigned i=0;i<SOCK_MAX;++i)if(refs[i]&&sockets[i].state==SOCK_LISTEN)
        for(unsigned j=0;j<sockets[i].npending;++j){unsigned id=sockets[i].pending[j];if(is_socket(id))refs[id-SOCK_BASE]=1;}
}
static void socket_gc(void){
    unsigned char refs[SOCK_MAX];socket_refs(refs);
    for(unsigned i=0;i<SOCK_MAX;++i){unsigned id=SOCK_BASE+i;struct local_socket *s=&sockets[i];
        if(s->state==SOCK_FREE||refs[i])continue;
        if(is_socket(s->peer)&&sockets[s->peer-SOCK_BASE].peer==id)sockets[s->peer-SOCK_BASE].peer=0;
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
    if(console_pending>=0){if(tty_signal(&console_tty,(uint8_t)console_pending)){if(console_tty.attr.c_lflag&ECHO){char e[]={'^',(char)(console_pending+'@'),'\r','\n'};console_write(e,sizeof(e));}console_pending=-1;return;}uint8_t e[TTY_ECHO_MAX];unsigned n;if(tty_input(&console_tty,(uint8_t)console_pending,e,&n)){console_pending=-1;console_write((const char *)e,n);}}
}
/* PTY master injects input; slave writes terminal output. */
static unsigned pty_write(struct local_socket *s,struct local_socket *to,const uint8_t *b,unsigned count){
    unsigned i=0;for(;i<count;++i){uint8_t c=b[i];
        if(s->tty_role==1){if(tty_signal(&to->tty,c)){s->head=s->count=0;if(to->tty.attr.c_lflag&ECHO){socket_put(s,'^');socket_put(s,(uint8_t)(c+'@'));socket_put(s,'\r');socket_put(s,'\n');}continue;}uint8_t e[TTY_ECHO_MAX];unsigned n;if((to->tty.attr.c_lflag&ECHO)&&SOCK_CAP-s->count<TTY_ECHO_MAX)break;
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
        if(s->tty_role==1?(!to->tty.eof && to->tty.count<TTY_CAP && (!(to->tty.attr.c_lflag&ECHO)||SOCK_CAP-s->count>=TTY_ECHO_MAX)):(SOCK_CAP-to->count>=(s->tty_role==2?2u:1u)))r|=events&P9_POLLOUT;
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
static struct {char path[256],args[24][128],env[24][128];unsigned argc,envc,pending;} request;
extern void user_resume(const struct syscall_frame *,uint64_t);
extern int console_trygetchar(void);
extern void scheduler_timer_start(void),scheduler_timer_stop(void);
extern int power_request(unsigned);
static unsigned empty_proc(void) {for(unsigned i=0;i<P9_PROC_MAX;++i)if(procs[i].state==FREE)return i;return P9_PROC_MAX;}
static int defer(struct syscall_frame *f,int retry) {
    procs[current_slot].frame=*f;
    procs[current_slot].retrying=!!retry;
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
    while(j<nowned && owned[j]!=i)++j;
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
    case P9_SYS_SIGACTION: {
        if(!scheduling || !f->rdi || f->rdi>=NSIG){f->rax=(uint64_t)-22;break;}
        unsigned sig=(unsigned)f->rdi;struct process *me=&procs[current_slot];struct p9_sigaction a;
        if(f->rsi){if(sig==SIGSTOP||sig==SIGKILL){f->rax=(uint64_t)-22;break;}
            if(!user_access(f->rsi,sizeof(a),0)){f->rax=(uint64_t)-14;break;}a=*(const struct p9_sigaction *)(uintptr_t)f->rsi;
            if((a.flags&~(SA_RESTART|SA_NOCLDSTOP))||(a.handler>1&&(!user_exec(a.handler)||!user_exec(a.restorer)))){f->rax=(uint64_t)-22;break;}}
        if(f->rdx){if(!user_access(f->rdx,sizeof(a),PTE_W)){f->rax=(uint64_t)-14;break;}*(struct p9_sigaction *)(uintptr_t)f->rdx=me->actions[sig];}
        if(f->rsi){a.mask&=~P9_SIGUNMASKABLE;me->actions[sig]=a;if(a.handler==1)me->pending&=~P9_SIGBIT(sig);}f->rax=0;break;
    }
    case P9_SYS_SIGMASK: {
        if(!scheduling||f->rdi>2){f->rax=(uint64_t)-22;break;}
        struct process *me=&procs[current_slot];uint32_t mask=0;
        if(f->rsi){if(!user_access(f->rsi,4,0)){f->rax=(uint64_t)-14;break;}mask=*(const uint32_t *)(uintptr_t)f->rsi;}
        if(f->rdx){if(!user_access(f->rdx,4,PTE_W)){f->rax=(uint64_t)-14;break;}*(uint32_t *)(uintptr_t)f->rdx=me->sigmask;}
        if(f->rsi){if(f->rdi==SIG_BLOCK)me->sigmask|=mask;else if(f->rdi==SIG_UNBLOCK)me->sigmask&=~mask;else me->sigmask=mask;me->sigmask&=~P9_SIGUNMASKABLE;}
        f->rax=0;return defer(f,0);
    }
    case P9_SYS_SIGPENDING:
        if(!scheduling||!user_access(f->rdi,4,PTE_W)){f->rax=(uint64_t)-14;break;}
        *(uint32_t *)(uintptr_t)f->rdi=procs[current_slot].pending&procs[current_slot].sigmask;f->rax=0;break;
    case P9_SYS_ALARM: {
        if(!scheduling||f->rdi>UINT32_MAX){f->rax=(uint64_t)-22;break;}
        struct process *me=&procs[current_slot];uint64_t now=clock_ns(),left=me->alarm_deadline>now?me->alarm_deadline-now:0;
        if(f->rdi && f->rdi>(UINT64_MAX-now)/1000000000){f->rax=(uint64_t)-22;break;}
        me->alarm_deadline=f->rdi?now+f->rdi*1000000000:0;f->rax=(left+999999999)/1000000000;break;
    }
    case P9_SYS_UMASK:
        if(!scheduling){f->rax=(uint64_t)-22;break;}
        {unsigned old=procs[current_slot].umask;procs[current_slot].umask=(unsigned)f->rdi&0777;f->rax=old;}break;
    case P9_SYS_MOUNT: case P9_SYS_UMOUNT: {
        if(!scheduling){f->rax=(uint64_t)-1;break;}
        char raw[256],path[256];int mounting=f->rax==P9_SYS_MOUNT;
        if(!copystr(mounting?f->rsi:f->rdi,raw,sizeof(raw))||!path_join(raw,path)){f->rax=(uint64_t)-22;break;}
        if(mount_cwd_busy(path)){f->rax=(uint64_t)-16;break;}
        if(!mounting){struct filesystem *owner=vfs_at(&ns,path);if(!owner){f->rax=(uint64_t)-22;break;}
            if(mount_open_busy(owner)){f->rax=(uint64_t)-16;break;}
            f->rax=(uint64_t)vfs_mount_remove(&ns,path);break;}
        if(f->rdx>1 || (f->rdx && !power_is_qemu() && boot_mode!=P9_RD_MODE)){f->rax=(uint64_t)-30;break;}
        if(!copystr(f->rdi,raw,sizeof(raw))){f->rax=(uint64_t)-14;break;}
        struct volume v;if(!devfs_volume(devfs_lookup(raw),&v)){f->rax=(uint64_t)-19;break;}
        if(storage_disk_installing(v.dev)||raw_conflict(v.dev,1)){f->rax=(uint64_t)-16;break;}
        f->rax=(uint64_t)vfs_mount_add(&ns,path,&v,(int)f->rdx);break;
    }
    case P9_SYS_DMESG: {
        if(f->rsi>P9_KMSG_SIZE){f->rax=(uint64_t)-22;break;}
        if(!f->rsi){f->rax=0;break;}
        if(!user_access(f->rdi,f->rsi,PTE_W)){f->rax=(uint64_t)-14;break;}
        f->rax=console_messages((char *)(uintptr_t)f->rdi,(size_t)f->rsi);break;
    }
    case P9_SYS_DISKINFO: {
        unsigned id=descriptor(f->rdi);if(id<4||id>=PIPE_BASE||!files[id-4].disk.dev){f->rax=(uint64_t)-25;break;}
        if(!user_access(f->rsi,sizeof(struct p9_diskinfo),PTE_W)){f->rax=(uint64_t)-14;break;}
        const struct volume *v=&files[id-4].disk;
        *(struct p9_diskinfo *)(uintptr_t)f->rsi=(struct p9_diskinfo){v->count,v->first,512,raw_writable(v)&&files[id-4].access,vfs_disk_busy(&ns,v->dev),0};f->rax=0;break;
    }
    case P9_SYS_FIONREAD: {
        unsigned id=descriptor(f->rdi);if(!id){f->rax=(uint64_t)-9;break;}
        if(!is_socket(id)||sockets[id-SOCK_BASE].state!=SOCK_CONNECTED){f->rax=(uint64_t)-25;break;}
        if(!user_access(f->rsi,sizeof(int),PTE_W)){f->rax=(uint64_t)-14;break;}
        struct local_socket *s=&sockets[id-SOCK_BASE];
        *(int *)(uintptr_t)f->rsi=(int)(s->tty_role==2?s->tty.count:s->count);f->rax=0;break;
    }
    case P9_SYS_TTYNAME: {
        unsigned id=descriptor(f->rdi);if(!id){f->rax=(uint64_t)-9;break;}
        if(id>=4&&dev_kind(id)!=DEV_TTY){f->rax=(uint64_t)-25;break;}
        static const char name[]="/dev/tty";if(f->rdx<sizeof(name)){f->rax=(uint64_t)-34;break;}
        if(!user_access(f->rsi,sizeof(name),PTE_W)){f->rax=(uint64_t)-14;break;}
        for(unsigned i=0;i<sizeof(name);++i)((char *)(uintptr_t)f->rsi)[i]=name[i];
        f->rax=0;break;
    }
    case P9_SYS_FLOCK: {
        unsigned id=descriptor(f->rdi),op=(unsigned)f->rsi,kind=op&~4u;
        if(id<4||id>=PIPE_BASE||files[id-4].devdir||files[id-4].disk.dev){f->rax=(uint64_t)-9;break;}
        if(f->rsi>15||(kind!=1&&kind!=2&&kind!=8)){f->rax=(uint64_t)-22;break;}
        struct openfile *o=&files[id-4];if(kind==8){o->lock=0;f->rax=0;break;}
        if(o->lock==kind){f->rax=0;break;}
        /* Drop the old mode before upgrading to avoid two-reader deadlock. */
        o->lock=0;int conflict=0;
        for(unsigned i=4;i<PIPE_BASE;++i)if(i!=id&&busy(i)&&files[i-4].fs==o->fs&&files[i-4].node.ino==o->node.ino&&files[i-4].lock&&(kind==2||files[i-4].lock==2)){conflict=1;break;}
        if(conflict){if(op&4){f->rax=(uint64_t)-11;break;}return defer(f,1);}
        o->lock=kind;f->rax=0;break;
    }
    case P9_SYS_ENTROPY: {
        /* RDRAND is optional. Fail closed when absent or temporarily unavailable. */
        if(!f->rdi){f->rax=0;break;}
        if(f->rdi>256||!user_access(f->rsi,f->rdi,PTE_W)){f->rax=(uint64_t)-14;break;}
        uint32_t a=1,b,c,d;__asm__ volatile("cpuid":"+a"(a),"=b"(b),"=c"(c),"=d"(d));
        if(!(c&(1u<<30))){f->rax=(uint64_t)-38;break;}
        uint8_t tmp[256];unsigned good=1;
        for(unsigned i=0;i<f->rdi;){uint64_t v;unsigned char ok=0;for(unsigned j=0;j<10&&!ok;++j)__asm__ volatile("rdrand %0; setc %1":"=&r"(v),"=qm"(ok)::"cc");
            if(!ok){good=0;break;}for(unsigned j=0;j<8&&i<f->rdi;++j,++i)tmp[i]=(uint8_t)(v>>(8*j));}
        if(!good){f->rax=(uint64_t)-11;break;}
        for(unsigned i=0;i<f->rdi;++i)((uint8_t *)(uintptr_t)f->rsi)[i]=tmp[i];
        f->rax=0;break;
    }
    case P9_SYS_RUSAGE:
        if(!scheduling||f->rdi>1){f->rax=(uint64_t)-22;break;}
        f->rax=f->rdi?procs[current_slot].child_ns:procs[current_slot].run_ns;break;
    case P9_SYS_REALTIME: {uint64_t t=rtc_epoch();f->rax=t?t:(uint64_t)-5;break;}
    case P9_SYS_READLINK: {
        char raw[256],path[256],link[256];struct fsnode n;
        if(!copystr(f->rdi,raw,sizeof(raw))){f->rax=(uint64_t)-14;break;}
        struct filesystem *owner;
        if(!read_path(raw,path)||!namespace_resolve(path,0,&owner,&n)){f->rax=(uint64_t)-2;break;}
        int len=fs_readlink(owner,&n,link,sizeof(link));if(!len||!f->rdx){f->rax=(uint64_t)-22;break;}
        if((uint64_t)len>f->rdx)len=(int)f->rdx;
        if(!user_access(f->rsi,(size_t)len,PTE_W)){f->rax=(uint64_t)-14;break;}
        for(int i=0;i<len;++i)((char *)(uintptr_t)f->rsi)[i]=link[i];
        f->rax=(unsigned)len;break;
    }
    case P9_SYS_ACCESS: {
        if(f->rsi>7){f->rax=(uint64_t)-22;break;}char raw[256],path[256];struct fsnode node;
        if(!copystr(f->rdi,raw,sizeof(raw))){f->rax=(uint64_t)-14;break;}
        if(!((f->rsi&2)?path_join(raw,path):read_path(raw,path))){f->rax=(uint64_t)-2;break;}
        unsigned kind=devfs_lookup(path);if(kind>=DEV_DISK_BASE){struct volume v;f->rax=(!devfs_volume(kind,&v)||(f->rsi&1)||((f->rsi&2)&&!raw_writable(&v)))?(uint64_t)-13:0;break;}if(kind){f->rax=(f->rsi&1)&&kind!=DEV_DIR?(uint64_t)-13:(f->rsi&2)&&kind==DEV_DIR?(uint64_t)-13:0;break;}
        const char *rel=path;struct filesystem *owner=vfs_select(&ns,path,&rel);
        if(!((f->rsi&2)?fs_lookup(owner,rel,&node):namespace_resolve(path,1,&owner,&node))){f->rax=(uint64_t)-2;break;}
        if((f->rsi&1)&&(node.mode&FS_TYPE)!=FS_DIR&&!(node.mode&0111)){f->rax=(uint64_t)-13;break;}
        if(f->rsi&2){if(!owner->writable){f->rax=(uint64_t)-30;break;}
            if((node.mode&FS_TYPE)==FS_DIR){if(!owner->allocation||!ufs_write_path(owner,rel)){f->rax=(uint64_t)-13;break;}}
            else if((node.mode&FS_TYPE)!=FS_REG||!(node.mode&0222)||(!owner->full_paths&&(node.mode&0111))){f->rax=(uint64_t)-13;break;}}
        f->rax=0;break;
    }
    case P9_SYS_SIGSUSPEND: {
        if(!scheduling||!user_access(f->rdi,4,0)){f->rax=(uint64_t)-14;break;}
        struct process *me=&procs[current_slot];if(me->in_handler){f->rax=(uint64_t)-38;break;}if(!me->suspended){me->suspended=1;me->suspend_mask=me->sigmask;me->sigmask=*(const uint32_t *)(uintptr_t)f->rdi&~P9_SIGUNMASKABLE;}
        return defer(f,1);
    }
    case P9_SYS_SIGJUMP: {
        if(!scheduling||f->rsi>1||!f->rdi||!user_access(f->rdi-1,1,PTE_W)){f->rax=(uint64_t)-22;break;}
        struct process *me=&procs[current_slot];if(me->in_handler&&f->rdi>=me->interrupted.rsp){me->in_handler=0;me->polling=0;me->suspended=0;}
        if(f->rsi)me->sigmask=(uint32_t)f->rdx&~P9_SIGUNMASKABLE;
        f->rax=0;break;
    }
    case P9_SYS_SIGRETURN: {
        if(!scheduling||!procs[current_slot].in_handler){f->rax=(uint64_t)-22;break;}
        struct process *me=&procs[current_slot];*f=me->interrupted;me->sigmask=me->oldmask;me->in_handler=0;me->polling=me->interrupted_polling;me->poll_deadline=me->interrupted_deadline;
        uint64_t cr0;__asm__ volatile("mov %%cr0,%0":"=r"(cr0));if(!(cr0&8))__asm__ volatile("fxrstor64 %0"::"m"(me->interrupted_fp):"memory");
        return defer(f,0);
    }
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
        case P9_TTY_GET: case P9_TTY_SET: case P9_TTY_SETFLUSH: case P9_TTY_SETDRAIN:
            if(!user_access(f->rdx,sizeof(struct termios),f->rsi==P9_TTY_GET?PTE_W:0)){f->rax=(uint64_t)-14;break;}
            if(f->rsi==P9_TTY_GET){*(struct termios *)(uintptr_t)f->rdx=t->attr;f->rax=0;}
            else {
                /* Console writes are synchronous. PTY slave output drains
                 * when the master consumes its queued bytes. */
                if(f->rsi==P9_TTY_SETDRAIN && is_socket(id)){
                    struct local_socket *s=&sockets[id-SOCK_BASE];
                    if(s->tty_role==2 && s->peer && sockets[s->peer-SOCK_BASE].count)return defer(f,1);
                }
                f->rax=tty_set(t,(const struct termios *)(uintptr_t)f->rdx,f->rsi==P9_TTY_SETFLUSH)?0:(uint64_t)-22;
                if(!f->rax && t==&console_tty && f->rsi==P9_TTY_SETFLUSH)console_pending=-1;
            }break;
        case P9_TTY_GETWIN: case P9_TTY_SETWIN:
            if(!user_access(f->rdx,sizeof(struct winsize),f->rsi==P9_TTY_GETWIN?PTE_W:0)){f->rax=(uint64_t)-14;break;}
            if(f->rsi==P9_TTY_GETWIN)*(struct winsize *)(uintptr_t)f->rdx=t->win;else {t->win=*(const struct winsize *)(uintptr_t)f->rdx;signal_group(t->sid,t->fg,SIGWINCH);}f->rax=0;break;
        case P9_TTY_CTTY: {
            struct process *me=&procs[current_slot];int occupied=console_tty.sid==me->sid;
            for(unsigned j=0;j<SOCK_MAX;++j)if(sockets[j].state!=SOCK_FREE&&sockets[j].tty_role==2&&sockets[j].tty.sid==me->sid)occupied=1;
            if(me->sid!=me->pid||t->sid||occupied||!is_socket(id)||sockets[id-SOCK_BASE].tty_role!=2){f->rax=(uint64_t)-1;break;}
            t->sid=me->sid;t->fg=me->pgid;f->rax=0;break;
        }
        case P9_TTY_GETPGRP: case P9_TTY_SETPGRP: {
            struct process *me=&procs[current_slot];if(!t->sid||t->sid!=me->sid){f->rax=(uint64_t)-25;break;}
            if(f->rsi==P9_TTY_GETPGRP){f->rax=t->fg;break;}
            unsigned j;for(j=0;j<P9_PROC_MAX;++j)if(live(&procs[j])&&procs[j].sid==me->sid&&procs[j].pgid==f->rdx)break;
            if(j==P9_PROC_MAX){f->rax=(uint64_t)-1;break;}t->fg=(unsigned)f->rdx;f->rax=0;break;
        }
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
    case P9_SYS_FCNTL: {
        unsigned id=descriptor(f->rdi);if(!id){f->rax=(uint64_t)-9;break;}
        unsigned flags=id==1?0:id<4?1:dev_kind(id)?dev_mode(id):id>=PIPE_BASE&&id<DEV_BASE?(id-PIPE_BASE)%2:is_socket(id)?2:files[id-4].access|(files[id-4].append?P9_O_APPEND:0);
        if(is_socket(id)&&sockets[id-SOCK_BASE].nonblock)flags|=P9_O_NONBLOCK;
        switch(f->rsi){
        case P9_F_DUPFD:case P9_F_DUPFD_CLOEXEC:{if(f->rdx>=DESC_MAX){f->rax=(uint64_t)-22;break;}unsigned fd=(unsigned)f->rdx;while(fd<DESC_MAX&&desc[fd])++fd;if(fd==DESC_MAX){f->rax=(uint64_t)-24;break;}desc[fd]=id;dflags[fd]=f->rsi==P9_F_DUPFD_CLOEXEC?P9_FD_CLOEXEC:0;f->rax=fd;break;}
        case P9_F_GETFD:f->rax=dflags[f->rdi];break;
        case P9_F_SETFD:if(f->rdx&~(uint64_t)P9_FD_CLOEXEC)f->rax=(uint64_t)-22;else {dflags[f->rdi]=(unsigned char)f->rdx;f->rax=0;}break;
        case P9_F_GETFL:f->rax=flags;break;
        case P9_F_SETFL:if(is_socket(id)&&!(f->rdx&~(uint64_t)(2|P9_O_NONBLOCK))){sockets[id-SOCK_BASE].nonblock=!!(f->rdx&P9_O_NONBLOCK);f->rax=0;}
            else f->rax=f->rdx==flags?0:(uint64_t)-22;
            break;
        default:f->rax=(uint64_t)-22;break;
        }break;
    }
    case P9_SYS_BIND: case P9_SYS_CONNECT: case P9_SYS_LISTEN: case P9_SYS_ACCEPT: {
        socket_gc();unsigned id=descriptor(f->rdi);if(!is_socket(id)){f->rax=(uint64_t)-88;break;}
        struct local_socket *s=&sockets[id-SOCK_BASE];
        if(s->tty_role){f->rax=(uint64_t)-88;break;}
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
    case P9_SYS_FB_RECT: {
        if(!fb_owned(current_pid)){f->rax=(uint64_t)-13;break;}
        if(!user_access(f->rdi,sizeof(struct p9_fbrect),0)){f->rax=(uint64_t)-14;break;}
        struct p9_fbrect r=*(const struct p9_fbrect *)(uintptr_t)f->rdi;
        if(!r.width||r.width>P9_FB_RECT_WIDTH||!r.height||r.height>P9_FB_RECT_ROWS||r.stride<r.width||r.stride>P9_FB_RECT_WIDTH||r.reserved||(r.pixels&3)){f->rax=(uint64_t)-22;break;}
        if(!user_access(r.pixels,4ull*((r.height-1)*r.stride+r.width),0)){f->rax=(uint64_t)-14;break;}
        f->rax=fb_rect(current_pid,&r,(const uint32_t *)(uintptr_t)r.pixels)?0:(uint64_t)-22;break;
    }
    case P9_SYS_INPUT:
        if(!fb_owned(current_pid)){f->rax=(uint64_t)-13;break;}
        if(!user_access(f->rdi,sizeof(struct p9_input),PTE_W)){f->rax=(uint64_t)-14;break;}
        {struct p9_input e;int r=ps2_graphics_event(&e);if(r)*(struct p9_input *)(uintptr_t)f->rdi=e;f->rax=r;}break;
    case P9_SYS_MAP: f->rax=map_user(f->rdi);break;
    case P9_SYS_UNMAP: f->rax=(uint64_t)(int64_t)unmap_user(f->rdi,f->rsi);break;
    case P9_SYS_STAT: {
        char raw[256],path[256];struct fsnode n;
        if(!user_access(f->rsi,sizeof(struct p9_stat),PTE_W) || !copystr(f->rdi,raw,sizeof(raw))){f->rax=(uint64_t)-14;break;}
        if(!read_path(raw,path)){f->rax=(uint64_t)-2;break;}
        unsigned kind=devfs_lookup(path);struct filesystem *owner=&rootfs;
        if(kind==DEV_DIR)n=(struct fsnode){.mode=FS_DIR|0555,.ino=UINT32_MAX};
        else if(kind>=DEV_DISK_BASE){struct volume v;if(!devfs_volume(kind,&v)){f->rax=(uint64_t)-2;break;}n=(struct fsnode){.mode=((kind-DEV_DISK_BASE)%2?0020000:0060000)|(raw_writable(&v)?0600:0400),.ino=kind,.nlink=1,.size=v.count*512};}
        else if(kind)n=(struct fsnode){.mode=0020600};
        else if(!namespace_resolve(path,!f->rdx,&owner,&n)){f->rax=(uint64_t)-2;break;}
        struct p9_stat st=node_stat(&n);st.dev=vfs_device(&ns,owner);*(struct p9_stat *)(uintptr_t)f->rsi=st;f->rax=0;break;
    }
    case P9_SYS_EXIT: status=(unsigned)(f->rdi&255);exited=1;return 1;
    case P9_SYS_GETPID: f->rax=current_pid;break;
    case P9_SYS_GETPPID: f->rax=ppid;break;
    case P9_SYS_YIELD: if(scheduling){f->rax=0;return defer(f,0);} f->rax=0;break;
    case P9_SYS_FORK:
        if(!scheduling || empty_proc()==P9_PROC_MAX) {f->rax=(uint64_t)-11;break;}
        procs[current_slot].frame=*f;request.pending=REQ_FORK;return 1;
    case P9_SYS_WAITPID: {
        int64_t target=(int64_t)f->rdi;
        if(!scheduling || (f->rdx&~(P9_WNOHANG|P9_WUNTRACED|P9_WCONTINUED)) || target< -INT32_MAX || target>INT32_MAX) {f->rax=(uint64_t)-22;break;}
        if(f->rsi && !user_access(f->rsi,4,PTE_W)){f->rax=(uint64_t)-14;break;}
        int found=0;unsigned i;
        for(i=0;i<P9_PROC_MAX;++i){struct process *p=&procs[i];if(p->state==FREE||p->ppid!=current_pid)continue;
            if(!(target==-1||(target>0&&p->pid==(uint64_t)target)||(target==0&&p->pgid==procs[current_slot].pgid)||(target< -1&&p->pgid==(uint64_t)-target)))continue;
            found=1;unsigned result;
            if(p->state==ZOMBIE)result=p->result;
            else if((f->rdx&P9_WUNTRACED)&&p->stop_report){result=(p->stop_sig<<8)|127;p->stop_report=0;}
            else if((f->rdx&P9_WCONTINUED)&&p->cont_report){result=0xffff;p->cont_report=0;}else continue;
            if(f->rsi)*(uint32_t *)(uintptr_t)f->rsi=result;
            f->rax=p->pid;if(p->state==ZOMBIE){procs[current_slot].child_ns+=p->run_ns+p->child_ns;p->state=FREE;}break;
        }
        if(i<P9_PROC_MAX)break;
        if(!found){f->rax=(uint64_t)-10;break;}
        if(f->rdx&P9_WNOHANG){f->rax=0;break;}return defer(f,1);
    }
    case P9_SYS_PS: {
        if(f->rsi>P9_PROC_MAX || !user_access(f->rdi,f->rsi*sizeof(struct p9_procinfo),PTE_W)){f->rax=(uint64_t)-14;break;}
        unsigned n=0;struct p9_procinfo *out=(void *)(uintptr_t)f->rdi;
        for(unsigned i=0;i<P9_PROC_MAX && n<f->rsi;++i)if(procs[i].state!=FREE)out[n++]=(struct p9_procinfo){procs[i].pid,procs[i].ppid,procs[i].state};
        f->rax=n;break;
    }
    case P9_SYS_KILL: {
        int64_t target=(int64_t)f->rdi;unsigned sig=(unsigned)f->rsi;
        if(!scheduling||target< -INT32_MAX||target>INT32_MAX||f->rsi>=NSIG||target==-1){f->rax=(uint64_t)-22;break;}
        unsigned found=0,allowed=0;
        for(unsigned i=0;i<P9_PROC_MAX;++i){struct process *p=&procs[i];if(!live(p))continue;
            if(target>0?p->pid!=(uint64_t)target:p->pgid!=(target?(uint64_t)-target:procs[current_slot].pgid))continue;
            found=1;if(sig&&p->pid==1)continue;allowed=1;queue_signal(p,sig);}
        f->rax=allowed?0:(uint64_t)(found?-1:-3);if(allowed&&sig)return defer(f,0);break;
    }
    case P9_SYS_POWER: f->rax=f->rdi>2?(uint64_t)-22:!vfs_sync(&ns)?(uint64_t)-5:(uint64_t)power_request((unsigned)f->rdi);break;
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
        *(struct p9_fsinfo *)(uintptr_t)f->rdi=(struct p9_fsinfo){a.free_blocks,a.free_frags,a.free_inodes,a.first_block,a.first_inode,rootfs.type};f->rax=0;break;
    }
    case P9_SYS_FCHMOD: {
        unsigned id=descriptor(f->rdi);
        if(id<4||id>=PIPE_BASE||!files[id-4].fs){f->rax=(uint64_t)-9;break;}
        struct filesystem *owner=files[id-4].fs;
        if(!owner->metadata||!owner->allocation||!owner->full_paths){f->rax=(uint64_t)-30;break;}
        f->rax=f->rsi<=01777&&ufs_fchmod_tree(owner,files[id-4].node.ino,(unsigned)f->rsi)?0:(uint64_t)-22;break;
    }
    case P9_SYS_CHMOD: case P9_SYS_RENAME: {
        char raw[256],path[256],to[256];
        if(!copystr(f->rdi,raw,sizeof(raw)) || !path_join(raw,path)){f->rax=(uint64_t)-22;break;}
        const char *rel;struct filesystem *owner=vfs_select(&ns,path,&rel);
        if(!owner->metadata){f->rax=(uint64_t)-30;break;}
        if(f->rax==P9_SYS_CHMOD){f->rax=f->rsi<=(owner->full_paths?01777:0777) && (owner->allocation?ufs_chmod_tree(owner,rel,(unsigned)f->rsi):ufs_chmod(owner,rel,(unsigned)f->rsi))?0:(uint64_t)-22;break;}
        if(!copystr(f->rsi,raw,sizeof(raw)) || !path_join(raw,to)){f->rax=(uint64_t)-22;break;}
        const char *dst;struct filesystem *dest=vfs_select(&ns,to,&dst);if(dest!=owner){f->rax=(uint64_t)-18;break;}
        f->rax=(owner->allocation?ufs_move_tree(owner,rel,dst):ufs_rename(owner,rel,dst))?0:(uint64_t)-22;break;
    }
    case P9_SYS_ALLOC_ENABLED: f->rax=rootfs.allocation;break;
    case P9_SYS_SYMLINK: {
        char target[256],raw[256],path[256];if(!copystr(f->rdi,target,sizeof(target))||!copystr(f->rsi,raw,sizeof(raw))||!path_join(raw,path)){f->rax=(uint64_t)-22;break;}
        const char *rel;struct filesystem *owner=vfs_select(&ns,path,&rel);if(!owner->allocation||!owner->full_paths){f->rax=(uint64_t)-30;break;}
        f->rax=ufs_symlink_tree(owner,rel,target)?0:(uint64_t)-22;break;
    }
    case P9_SYS_UNLINK: case P9_SYS_MKDIR: case P9_SYS_RMDIR: {
        char raw[256],path[256];struct fsnode n;
        if(!copystr(f->rdi,raw,sizeof(raw)) || !path_join(raw,path)){f->rax=(uint64_t)-22;break;}
        const char *rel;struct filesystem *owner=vfs_select(&ns,path,&rel);
        if(vfs_at(&ns,path)){f->rax=(uint64_t)-16;break;}
        if(!owner->allocation || !ufs_write_path(owner,rel)){f->rax=(uint64_t)-30;break;}
        if(f->rax==P9_SYS_MKDIR){f->rax=f->rsi<=(owner->full_paths?01777:0777) && ufs_mkdir_tree(owner,rel,(unsigned)f->rsi&~procs[current_slot].umask)?0:(uint64_t)-28;break;}
        if(!fs_lookup(owner,rel,&n)){f->rax=(uint64_t)-2;break;}
        int inuse=0;for(unsigned j=0;j<FD_MAX;++j)if(busy(j+4) && files[j].fs==owner && files[j].node.ino==n.ino)inuse=1;
        if(f->rax==P9_SYS_RMDIR){for(unsigned j=0;j<P9_PROC_MAX;++j){if(procs[j].state==FREE || procs[j].state==ZOMBIE)continue;
                const char *p=j==current_slot?cwd:procs[j].cwd;unsigned k=0;while(path[k] && path[k]==p[k])++k;if(!path[k] && (!p[k] || p[k]=='/'))inuse=1;}}
        if(f->rax==P9_SYS_RMDIR)for(unsigned j=0;j<VFS_MOUNTS;++j)if(ns.mounts[j].fs.type && vfs_prefix(path,ns.mounts[j].path))inuse=1;
        if(inuse){f->rax=(uint64_t)-16;break;}
        f->rax=ufs_remove_tree(owner,rel,f->rax==P9_SYS_RMDIR)?0:(uint64_t)-22;break;
    }
    case P9_SYS_FTRUNCATE: {
        unsigned id=descriptor(f->rdi);
        if(id<4 || id>=PIPE_BASE || !files[id-4].access || !files[id-4].tmp){f->rax=(uint64_t)-9;break;}
        struct filesystem *owner=files[id-4].fs;
        if(!owner || !owner->metadata){f->rax=(uint64_t)-30;break;}
        f->rax=(owner->allocation?ufs_resize_tree(owner,&files[id-4].node,f->rsi):ufs_resize(owner,&files[id-4].node,f->rsi))?0:(uint64_t)-28;break;
    }
    case P9_SYS_SYNC: case P9_SYS_FSYNC: {
        if(f->rax==P9_SYS_FSYNC){unsigned id=descriptor(f->rdi);if(id<4 || id>=PIPE_BASE || files[id-4].devdir){f->rax=(uint64_t)-9;break;}
            if(files[id-4].disk.dev){f->rax=volume_flush(&files[id-4].disk)?0:(uint64_t)-5;break;}
            struct filesystem *fs=files[id-4].fs;f->rax=(!fs->writable||volume_flush(&fs->vol))?0:(uint64_t)-5;break;}
        f->rax=vfs_sync(&ns)?0:(uint64_t)-5;break;
    }
    case P9_SYS_WRITE: {
        unsigned id=descriptor(f->rdi);uint64_t requested=f->rdx;
        if(!id || (!is_socket(id) && id!=2 && id!=3 && !(id>=4 && id<PIPE_BASE && files[id-4].access!=0) && !(id>=DEV_BASE && id<SOCK_BASE && dev_mode(id)!=0) && !(id>=PIPE_BASE && id<DEV_BASE && (id-PIPE_BASE)%2))){f->rax=(uint64_t)-9;break;}
        int raw=id>=4 && id<PIPE_BASE && files[id-4].disk.dev;
        int allocated=id>=4&&id<PIPE_BASE&&files[id-4].fs&&files[id-4].fs->allocation&&files[id-4].tmp;
        unsigned limit=raw?BLOCK_BULK_SECTORS*512u:allocated&&files[id-4].fs->type==FS_UFS2?32768u:SOCK_CAP;
        if(requested>limit)requested=limit;
        int bulk=raw||allocated;
        if(!bulk && (!is_socket(id)||sockets[id-SOCK_BASE].tty_role)&&requested>1024)requested=1024;
        if(!user_access(f->rsi,requested,0)){f->rax=(uint64_t)-14;break;}
        if(!requested){f->rax=0;break;}
        if(is_socket(id)){socket_gc();struct local_socket *s=&sockets[id-SOCK_BASE];if(s->state!=SOCK_CONNECTED){f->rax=(uint64_t)-107;break;}if(!s->peer){f->rax=(uint64_t)-32;break;}
            struct local_socket *to=&sockets[s->peer-SOCK_BASE];
            if(s->tty_role){unsigned n=pty_write(s,to,(const uint8_t *)(uintptr_t)f->rsi,(unsigned)requested);if(n){f->rax=n;if(s->tty_role==2 && to->count>=SOCK_CAP/2)return defer(f,0);break;}if(s->nonblock){f->rax=(uint64_t)-11;break;}return defer(f,1);}
            unsigned n=SOCK_CAP-to->count;if(!n){if(s->nonblock){f->rax=(uint64_t)-11;break;}return defer(f,1);}if(n>requested)n=(unsigned)requested;
            unsigned off=(to->head+to->count)%SOCK_CAP,first=SOCK_CAP-off;if(first>n)first=n;
            const uint8_t *src=(const void *)(uintptr_t)f->rsi;copy_page(to->data+off,src,first);if(first<n)copy_page(to->data,src+first,n-first);
            to->count+=n;f->rax=n;break;}
        if(id>=4 && id<PIPE_BASE){
            struct openfile *of=&files[id-4];
            if(of->disk.dev){
                if(!raw_writable(&of->disk)){f->rax=(uint64_t)-30;break;}
                if(!volume_write(&of->disk,of->offset,(const void *)(uintptr_t)f->rsi,(size_t)requested)){f->rax=(uint64_t)-5;break;}
                of->offset+=requested;f->rax=requested;break;
            }
            struct filesystem *owner=of->fs;
            if(!owner || !owner->writable){f->rax=(uint64_t)-30;break;}
            if(!fs_inode(owner,of->node.ino,&of->node)){f->rax=(uint64_t)-5;break;}
            if(owner->allocation && of->tmp){
                if(of->append)of->offset=of->node.size;
                if(!ufs_write_alloc(owner,&of->node,of->offset,(const void *)(uintptr_t)f->rsi,(size_t)requested)){f->rax=(uint64_t)-28;break;}
                of->offset+=requested;f->rax=requested;break;
            } else if(of->append){if(!of->tmp || !ufs_append(owner,&of->node,(const void *)(uintptr_t)f->rsi,(size_t)requested)){f->rax=(uint64_t)-28;break;}of->offset=of->node.size;f->rax=requested;break;}
            if(of->offset>of->node.size || requested>of->node.size-of->offset){f->rax=(uint64_t)-28;break;}
            if(!fs_write(owner,&of->node,of->offset,(const void *)(uintptr_t)f->rsi,(size_t)requested)){f->rax=(uint64_t)-5;break;}
            of->offset+=requested;f->rax=requested;break;
        }
        if(id>=PIPE_BASE && id<DEV_BASE){
            if(!busy(id-1)){f->rax=(uint64_t)-32;if(scheduling){queue_signal(&procs[current_slot],SIGPIPE);return defer(f,0);}break;}
            struct pipebuf *b=&pipes[(id-PIPE_BASE)/2];unsigned n=sizeof(b->data)-b->count;
            if(!n || (requested<=sizeof(b->data) && n<requested))return defer(f,1);
            if(n>requested)n=(unsigned)requested;
            for(unsigned i=0;i<n;++i)b->data[(b->head+b->count+i)%sizeof(b->data)]=((const uint8_t *)(uintptr_t)f->rsi)[i];
            b->count+=n;f->rax=n;break;
        }
        if(id==2 || id==3 || dev_kind(id)==DEV_TTY)console_write((const char *)(uintptr_t)f->rsi,(size_t)requested);
        f->rax=requested;break;
    }
    case P9_SYS_OPEN: {
        unsigned flags=(unsigned)f->rsi,access=flags&3;
        if(f->rsi>127 || access>2 || (flags&~(3u|P9_O_APPEND|P9_O_CREAT|P9_O_TRUNC|P9_O_EXCL)) || ((flags&(P9_O_APPEND|P9_O_TRUNC)) && !access) || ((flags&P9_O_EXCL) && !(flags&P9_O_CREAT))) {f->rax=(uint64_t)-22;break;}
        if(!rootfs.type) {f->rax=(uint64_t)-2;break;}
        char raw[256],path[256];if(!copystr(f->rdi,raw,sizeof(raw))) {f->rax=(uint64_t)-14;break;}
        int ro=!access&&!(flags&P9_O_CREAT);
        if(!(ro?read_path(raw,path):path_join(raw,path))){f->rax=(uint64_t)-2;break;}
        unsigned fd=slot(),id=4;
        if(fd==DESC_MAX){f->rax=(uint64_t)-24;break;}
        unsigned kind=devfs_lookup(path),dev=kind==DEV_NULL_NODE?DEV_NULL:kind==DEV_ZERO_NODE?DEV_ZERO:kind==DEV_CONSOLE_NODE?DEV_TTY:0;
        if(kind==DEV_TTY_NODE){
            if(!scheduling){f->rax=(uint64_t)-6;break;}
            if(console_tty.sid&&console_tty.sid==procs[current_slot].sid)dev=DEV_TTY;
            else {socket_gc();unsigned j;for(j=0;j<SOCK_MAX;++j)if(sockets[j].state==SOCK_CONNECTED&&sockets[j].tty_role==2&&sockets[j].tty.sid==procs[current_slot].sid&&busy(SOCK_BASE+j))break;
                if(j==SOCK_MAX){f->rax=(uint64_t)-6;break;}
                if(access!=2||flags!=2){f->rax=(uint64_t)-22;break;}
                desc[fd]=SOCK_BASE+j;f->rax=fd;break;}
        }
        if(dev){if(flags&P9_O_EXCL){f->rax=(uint64_t)-17;break;}desc[fd]=dev+access;f->rax=fd;break;}
        while(id<FD_MAX+4 && busy(id)) ++id;
        if(fd==DESC_MAX || id==FD_MAX+4) {f->rax=(uint64_t)-24;break;}
        if(kind>=DEV_DISK_BASE){struct volume v;
            if(flags!=access){f->rax=(uint64_t)-22;break;}
            if(!devfs_volume(kind,&v)){f->rax=(uint64_t)-2;break;}
            if(storage_disk_installing(v.dev)){f->rax=(uint64_t)-16;break;}
            if(access && !raw_writable(&v)){f->rax=(uint64_t)-30;break;}
            if(raw_conflict(v.dev,access)){f->rax=(uint64_t)-16;break;}
            files[id-4]=(struct openfile){.node={.mode=((kind-DEV_DISK_BASE)%2?0020000:0060000)|(access?0600:0400),.ino=kind,.nlink=1,.size=v.count*512},.disk=v,.access=access};desc[fd]=id;f->rax=fd;break;
        }
        const char *rel;struct filesystem *owner=vfs_select(&ns,path,&rel);
        if(access && !owner->writable){f->rax=(uint64_t)-30;break;}
        struct fsnode node;
        if(kind==DEV_DIR)node=(struct fsnode){.mode=FS_DIR|0555,.ino=UINT32_MAX};
        else if(!(ro?namespace_resolve(path,1,&owner,&node):fs_lookup(owner,rel,&node))) {
            if(!(flags&P9_O_CREAT)){f->rax=(uint64_t)-2;break;}
            if(!owner->allocation || !ufs_write_path(owner,rel)){f->rax=(uint64_t)-30;break;}
            if(f->rdx>(owner->full_paths?0777:0666) || !ufs_create_tree(owner,rel,(unsigned)f->rdx&~procs[current_slot].umask,&node)){f->rax=(uint64_t)-28;break;}
        } else if((flags&P9_O_EXCL) && (flags&P9_O_CREAT)){f->rax=(uint64_t)-17;break;}
        if((node.mode&FS_TYPE)!=FS_REG && (node.mode&FS_TYPE)!=FS_DIR){f->rax=(uint64_t)-2;break;}
        if(access && ((node.mode&FS_TYPE)!=FS_REG || !(node.mode&0222) || (!owner->full_paths&&(node.mode&0111)))){f->rax=(uint64_t)-13;break;}
        unsigned tmp=owner->allocation?ufs_write_path(owner,rel):ufs_tmp_path(rel);
        if((flags&P9_O_TRUNC) && (!owner->allocation || !tmp || !ufs_resize_tree(owner,&node,0))){f->rax=(uint64_t)-30;break;}
        if((flags&P9_O_APPEND) && (!owner->metadata || !tmp)){f->rax=(uint64_t)-30;break;}
        files[id-4].fs=owner;files[id-4].disk=(struct volume){0};files[id-4].lock=0;files[id-4].append=!!(flags&P9_O_APPEND);files[id-4].tmp=tmp;files[id-4].access=access;files[id-4].node=node;files[id-4].offset=0;files[id-4].devdir=kind==DEV_DIR;desc[fd]=id;f->rax=fd;break;
    }
    case P9_SYS_RUN: case P9_SYS_EXECVE: {
        if(!scheduling || (f->rax==P9_SYS_RUN && empty_proc()==P9_PROC_MAX)) {f->rax=(uint64_t)-11;break;}
        char raw[256];if(!copystr(f->rdi,raw,sizeof(raw)) || !read_path(raw,request.path) || !copyvec(f->rsi,request.args,24,&request.argc) || !copyvec(f->rdx,request.env,24,&request.envc) || !request.argc) {f->rax=(uint64_t)-22;break;}
        procs[current_slot].frame=*f;request.pending=f->rax==P9_SYS_RUN?REQ_RUN:REQ_EXEC;return 1;
    }
    case P9_SYS_CHDIR: {
        char raw[256],path[256];struct fsnode n;
        if(!copystr(f->rdi,raw,sizeof(raw))) {f->rax=(uint64_t)-14;break;}
        if(!path_join(raw,path) || !namespace_lookup(path,&n) || (n.mode&FS_TYPE)!=FS_DIR) {f->rax=(uint64_t)-2;break;}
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
        if(!id || fd>=DESC_MAX) {f->rax=(uint64_t)(id && f->rax==P9_SYS_DUP?-24:-9);break;}if(fd!=f->rdi){desc[fd]=id;dflags[fd]=0;}f->rax=fd;break;
    }
    case P9_SYS_CLOSE:
    case P9_SYS_LSEEK:
    case P9_SYS_FSTAT:
    case P9_SYS_READDIR: {
        unsigned id=descriptor(f->rdi);
        if(!id) {f->rax=(uint64_t)-9;break;}
        if(f->rax==P9_SYS_CLOSE) {desc[f->rdi]=dflags[f->rdi]=0;f->rax=0;break;}
        if(id<4 || id>=PIPE_BASE) {
            if(f->rax==P9_SYS_FSTAT) {if(!user_access(f->rsi,sizeof(struct p9_stat),PTE_W)) {f->rax=(uint64_t)-14;break;} *(struct p9_stat *)(uintptr_t)f->rsi=(struct p9_stat){.mode=(is_socket(id)&&!sockets[id-SOCK_BASE].tty_role?0140000:id>=PIPE_BASE && id<DEV_BASE?0010000:0020000)|0600,.nlink=1};f->rax=0;break;}
            f->rax=(uint64_t)-29;break;
        }
        unsigned fd=id-4;struct fsnode *n=&files[fd].node;struct filesystem *owner=files[fd].fs;
        if(!files[fd].disk.dev && !files[fd].devdir && !fs_inode(owner,n->ino,n)){f->rax=(uint64_t)-5;break;}
        if(f->rax==P9_SYS_LSEEK) {
            if(f->rdx>2 || (!files[fd].disk.dev && (n->mode&FS_TYPE)!=FS_REG)){f->rax=(uint64_t)-22;break;}
            uint64_t base=f->rdx==1?files[fd].offset:f->rdx==2?n->size:0,at;
            if((int64_t)f->rsi<0){uint64_t d=0-f->rsi;if(d>base){f->rax=(uint64_t)-22;break;}at=base-d;}
            else {if(f->rsi>UINT64_MAX-base){f->rax=(uint64_t)-22;break;}at=base+f->rsi;}
            if((at>n->size && !(owner && owner->allocation && files[fd].tmp && files[fd].access)) || at>INT64_MAX){f->rax=(uint64_t)-22;break;}
            files[fd].offset=at;f->rax=at;break;
        }
        if(f->rax==P9_SYS_FSTAT) {
            if(!user_access(f->rsi,sizeof(struct p9_stat),PTE_W)) {f->rax=(uint64_t)-14;break;}
            struct p9_stat st=node_stat(n);if(owner)st.dev=vfs_device(&ns,owner);
            *(struct p9_stat *)(uintptr_t)f->rsi=st;f->rax=0;break;
        }
        if(files[fd].disk.dev){f->rax=(uint64_t)-20;break;}
        if(!user_access(f->rsi,sizeof(struct p9_dirent),PTE_W)) {f->rax=(uint64_t)-14;break;}
        struct fsdent dent;int result;
        if(files[fd].devdir)result=devfs_next(&files[fd].offset,&dent);
        else result=fs_next(owner,n,&files[fd].offset,&dent);
        if(result==1) {
            struct p9_dirent *out=(struct p9_dirent *)(uintptr_t)f->rsi;out->ino=dent.ino;
            unsigned i=0;for(;dent.name[i];++i) out->name[i]=dent.name[i];for(;i<sizeof(out->name);++i) out->name[i]=0;
        }
        f->rax=result<0?(uint64_t)-5:(uint64_t)result;break;
    }
    case P9_SYS_READ: {
        if(!descriptor(f->rdi) || (descriptor(f->rdi)>1 && descriptor(f->rdi)<4) || (descriptor(f->rdi)>=PIPE_BASE && descriptor(f->rdi)<DEV_BASE && (descriptor(f->rdi)-PIPE_BASE)%2)) {f->rax=(uint64_t)-9;break;}
        unsigned id=descriptor(f->rdi);uint64_t requested=f->rdx;
        int raw=id>=4 && id<PIPE_BASE && files[id-4].disk.dev;
        int regular=id>=4&&id<PIPE_BASE&&files[id-4].fs&&(files[id-4].node.mode&FS_TYPE)==FS_REG;
        unsigned limit=raw?BLOCK_BULK_SECTORS*512u:regular?32768u:SOCK_CAP;
        if(requested>limit)requested=limit;
        if(!raw&&!regular&&(!is_socket(id)||sockets[id-SOCK_BASE].tty_role)&&requested>1024)requested=1024;
        if(!user_access(f->rsi,requested,PTE_W)) {f->rax=(uint64_t)-14;break;}
        if(!requested) {f->rax=0;break;}
        if(is_socket(id)){socket_gc();struct local_socket *s=&sockets[id-SOCK_BASE];if(s->state!=SOCK_CONNECTED){f->rax=(uint64_t)-107;break;}
            if(s->tty_role==2 && s->tty.sid==procs[current_slot].sid && s->tty.fg && s->tty.fg!=procs[current_slot].pgid){
                struct process *me=&procs[current_slot];if((me->sigmask&P9_SIGBIT(SIGTTIN))||me->actions[SIGTTIN].handler==1){f->rax=(uint64_t)-5;break;}signal_group(me->sid,me->pgid,SIGTTIN);return defer(f,1);}
            if(s->tty_role==2){if(tty_ready(&s->tty)){f->rax=tty_read(&s->tty,(uint8_t *)(uintptr_t)f->rsi,(size_t)requested);break;}if(!s->peer||(!(s->tty.attr.c_lflag&ICANON)&&!s->tty.attr.c_cc[VMIN])){f->rax=0;break;}if(s->nonblock){f->rax=(uint64_t)-11;break;}return defer(f,1);}
            unsigned n=s->count;if(!n){if(!s->peer){f->rax=0;break;}if(s->nonblock){f->rax=(uint64_t)-11;break;}return defer(f,1);}if(n>requested)n=(unsigned)requested;
            unsigned first=SOCK_CAP-s->head;if(first>n)first=n;uint8_t *dst=(void *)(uintptr_t)f->rsi;
            copy_page(dst,s->data+s->head,first);if(first<n)copy_page(dst+first,s->data,n-first);
            s->head=(s->head+n)%SOCK_CAP;s->count-=n;f->rax=n;break;}
        if(id>=DEV_BASE && dev_mode(id)==1){f->rax=(uint64_t)-9;break;}
        if(dev_kind(id)==DEV_NULL){f->rax=0;break;}
        if(dev_kind(id)==DEV_ZERO){for(unsigned i=0;i<requested;++i)((uint8_t *)(uintptr_t)f->rsi)[i]=0;f->rax=requested;break;}
        if(id>=PIPE_BASE && id<DEV_BASE){
            struct pipebuf *b=&pipes[(id-PIPE_BASE)/2];unsigned n=b->count;
            if(!n){if(!busy(id+1)){f->rax=0;break;}return defer(f,1);}
            if(n>requested)n=(unsigned)requested;
            for(unsigned i=0;i<n;++i)((uint8_t *)(uintptr_t)f->rsi)[i]=b->data[(b->head+i)%sizeof(b->data)];
            b->head=(b->head+n)%sizeof(b->data);b->count-=n;f->rax=n;break;
        }
        if(id==1 || dev_kind(id)==DEV_TTY) {
            if(!scheduling){*(uint8_t *)(uintptr_t)f->rsi=(uint8_t)console_getchar();f->rax=1;break;}
            if(scheduling && console_tty.sid==procs[current_slot].sid && console_tty.fg!=procs[current_slot].pgid){struct process *me=&procs[current_slot];if((me->sigmask&P9_SIGBIT(SIGTTIN))||me->actions[SIGTTIN].handler==1){f->rax=(uint64_t)-5;break;}signal_group(me->sid,me->pgid,SIGTTIN);return defer(f,1);}
            if(!console_tty.count&&!console_tty.eof)console_feed();
            if(!tty_ready(&console_tty) && ((console_tty.attr.c_lflag&ICANON)||console_tty.attr.c_cc[VMIN]))return defer(f,1);
            f->rax=tty_read(&console_tty,(uint8_t *)(uintptr_t)f->rsi,(size_t)requested);break;
        }
        {
            unsigned fd=descriptor(f->rdi)-4;struct fsnode *n=&files[fd].node;struct filesystem *owner=files[fd].fs;
            if(files[fd].access==1){f->rax=(uint64_t)-9;break;}
            if(files[fd].disk.dev){struct openfile *o=&files[fd];uint64_t count=o->offset<o->node.size?o->node.size-o->offset:0;if(count>requested)count=requested;
                if(!volume_read(&o->disk,o->offset,(void *)(uintptr_t)f->rsi,(size_t)count)){f->rax=(uint64_t)-5;break;}o->offset+=count;f->rax=count;break;}
            if(!files[fd].devdir && !fs_inode(owner,n->ino,n)){f->rax=(uint64_t)-5;break;}
            if((n->mode&FS_TYPE)!=FS_REG) {f->rax=(uint64_t)-21;break;}
            uint64_t count=files[fd].offset<n->size?n->size-files[fd].offset:0;if(!count){f->rax=0;break;}if(count>requested) count=requested;
            if(!fs_read(owner,n,files[fd].offset,(void *)(uintptr_t)f->rsi,(size_t)count)) {f->rax=(uint64_t)-5;break;}
            files[fd].offset+=count;f->rax=count;break;
        }
    }
    case P9_SYS_UPTIME: f->rax=clock_ns();break;
    case P9_SYS_MEMINFO: {
        struct p9_meminfo m={current_pmm->total,current_pmm->available};
        if(!user_access(f->rdi,sizeof(m),PTE_W)) {f->rax=(uint64_t)-14;break;}
        for(size_t i=0;i<sizeof(m);++i) ((uint8_t *)(uintptr_t)f->rdi)[i]=((const uint8_t *)&m)[i];
        f->rax=0;break;
    }
    case P9_SYS_ISATTY: {unsigned id=descriptor(f->rdi);f->rax=id?(id<4 || dev_kind(id)==DEV_TTY || (is_socket(id)&&sockets[id-SOCK_BASE].tty_role)):(uint64_t)-9;break;}
    case P9_SYS_INSTALL:
        if(!scheduling || current_pid!=1 || boot_mode!=P9_RD_MODE || f->rdi>2 || f->rsi>=6 || f->rdx>UINT32_MAX)f->rax=(uint64_t)-1;
        else if(f->rdi==P9_INSTALL_BEGIN && (raw_busy()||any_secondary_mount()))f->rax=(uint64_t)-16;
        else f->rax=(uint64_t)install_control((unsigned)f->rdi,(unsigned)f->rsi,(unsigned)f->rdx);
        break;
    case P9_SYS_BOOTMODE: f->rax=boot_mode;break;
    default: f->rax=(uint64_t)-38;break;
    }
    return 0;
}
int user_fault(const uint64_t *f) {
    if(!active || (f[3]&3)!=3 || f[0]==2 || f[0]==8 || f[0]==18) return 0;
    if(scheduling){klog("user: pid %u exception %u at %p",current_pid,(unsigned)f[0],(uint64_t)f[2]);
        if(f[0]==14){uint64_t cr2;__asm__ volatile("mov %%cr2,%0":"=r"(cr2));klog("user: fault address %p stack %p error %p",cr2,f[5],f[1]);}}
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
#define IMAGE_PAGES 512u
static int disk_prepare(struct pmm *p,const char *path,struct user_image *im) {
    if(nowned)halt();
    select_bank(scratch_bank);
    struct fsnode n;struct filesystem *owner;if(!namespace_resolve(path,1,&owner,&n) || (n.mode&FS_TYPE)!=FS_REG || !(n.mode&0111) || !n.size || n.size>IMAGE_PAGES*PAGE_SIZE) return 0;
    uint64_t pages[IMAGE_PAGES];unsigned count=0;int ok=0;
    while(count<(n.size+PAGE_SIZE-1)/PAGE_SIZE) {uint64_t pa=pmm_alloc(p,0,UINT64_MAX);if(!pa) goto done;if(!vm_map(IMAGE_VA+count*PAGE_SIZE,pa,VM_WRITE)) {pmm_free(p,pa);goto done;}pages[count++]=pa;}
    if(fs_read(owner,&n,0,(void *)(uintptr_t)IMAGE_VA,n.size) && elf_user_parse((void *)(uintptr_t)IMAGE_VA,n.size,im)) ok=prepare(p,im,(void *)(uintptr_t)IMAGE_VA);
 done:
    while(count) {--count;if(!vm_unmap(IMAGE_VA+count*PAGE_SIZE) || !pmm_free(p,pages[count])) halt();}return ok;
}
static uint64_t start_stack(void) {
    uint64_t pa=leaves[USER_VPAGES-1]&UINT64_C(0x000ffffffffff000);
    if(!vm_map(VM_BASE,pa,VM_WRITE)) return 0;
    uint8_t *b=(uint8_t *)(uintptr_t)VM_BASE;unsigned pos=4096;uint64_t av[24],ev[24];
    unsigned bytes=(1+request.argc+1+request.envc+1+2)*8+16;for(unsigned g=0;g<2;++g)for(unsigned i=0;i<(g?request.envc:request.argc);++i){const char *s=g?request.env[i]:request.args[i];while(*s++){++bytes;}++bytes;}
    if(bytes>4096){vm_unmap(VM_BASE);return 0;}
    for(unsigned group=0;group<2;++group) {unsigned n=group?request.envc:request.argc;for(unsigned i=0;i<n;++i) {const char *s=group?request.env[i]:request.args[i];unsigned len=0;while(s[len]) ++len;++len;pos-=len;for(unsigned j=0;j<len;++j)b[pos+j]=s[j];(group?ev:av)[i]=USER_TOP-4096+pos;}}
    unsigned words=1+request.argc+1+request.envc+1+2;pos=(pos-words*8)&~15u;uint64_t *v=(uint64_t *)(void *)(b+pos);*v++=request.argc;for(unsigned i=0;i<request.argc;++i)*v++=av[i];*v++=0;for(unsigned i=0;i<request.envc;++i)*v++=ev[i];*v++=0;*v++=0;*v=0;
    if(!vm_unmap(VM_BASE)) halt();
    return USER_TOP-4096+pos;
}
/* Leave mapped pages in the process bank across scheduling boundaries. */
static void save_process(struct process *s) {
    if(current_bank==scratch_bank){scratch_bank=s->bank;s->bank=current_bank;}
    else if(s->bank!=current_bank)halt();
    s->n=nowned;s->brk=current_brk;s->pid=current_pid;s->ppid=ppid;
    for(unsigned i=0;i<DESC_MAX;++i){s->desc[i]=desc[i];s->dflags[i]=dflags[i];}
    copy_page(s->cwd,cwd,sizeof cwd);nowned=0;
}
static void load_process(struct process *s) {
    select_bank(s->bank);install_tables();
    nowned=s->n;current_brk=s->brk;current_pid=s->pid;ppid=s->ppid;
    for(unsigned i=0;i<DESC_MAX;++i){desc[i]=s->desc[i];dflags[i]=s->dflags[i];}
    copy_page(cwd,s->cwd,sizeof cwd);
}
static void release_saved(struct pmm *p,struct process *s) {
    uint64_t *pt=bank_leaves(s->bank);unsigned *slots=bank_slots(s->bank);
    while(s->n){unsigned i=slots[--s->n];uint64_t pa=pt[i]&UINT64_C(0x000ffffffffff000);pt[i]=0;if(!pmm_free(p,pa))halt();}
}
static int clone_pages(struct pmm *p,struct process *dst,const struct process *src) {
    uint64_t *from=bank_leaves(src->bank),*to=bank_leaves(dst->bank);
    unsigned *ss=bank_slots(src->bank),*ds=bank_slots(dst->bank);
    dst->n=0;
    for(unsigned i=0;i<src->n;++i){
        unsigned slot=ss[i];uint64_t entry=from[slot],pa=pmm_alloc(p,0,UINT64_MAX);if(!pa)goto fail;
        if(!vm_map(VM_BASE,entry&UINT64_C(0x000ffffffffff000),0)){pmm_free(p,pa);goto fail;}
        if(!vm_map(VM_BASE+PAGE_SIZE,pa,VM_WRITE)){vm_unmap(VM_BASE);pmm_free(p,pa);goto fail;}
        copy_page((void *)(uintptr_t)(VM_BASE+PAGE_SIZE),(const void *)(uintptr_t)VM_BASE,PAGE_SIZE);
        if(!vm_unmap(VM_BASE+PAGE_SIZE)||!vm_unmap(VM_BASE))halt();
        ds[dst->n++]=slot;to[slot]=(entry&~UINT64_C(0x000ffffffffff000))|pa;
    }
    return 1;
 fail:release_saved(p,dst);return 0;
}
static void close_exec(void){for(unsigned i=0;i<DESC_MAX;++i)if(dflags[i]&P9_FD_CLOEXEC)desc[i]=dflags[i]=0;}
static void new_frame(struct process *s,uint64_t entry,uint64_t sp) {
    for(unsigned i=0;i<sizeof(s->fp);++i)s->fp[i]=0;
    s->execed=1;s->polling=0;s->retrying=0;s->in_handler=0;s->suspended=0;
    for(unsigned i=1;i<NSIG;++i)if(s->actions[i].handler!=1)s->actions[i]=(struct p9_sigaction){0};
    s->fp[0]=0x7f;s->fp[1]=3;s->fp[24]=0x80;s->fp[25]=0x1f;
    s->frame=(struct syscall_frame){0};s->frame.rip=entry;s->frame.rsp=sp;s->frame.cs=0x3b;s->frame.ss=0x33;s->frame.rflags=0x202;
}
static void wake_parents(void) {
    for(unsigned i=1;i<P9_PROC_MAX;++i)if(procs[i].state!=FREE){
        unsigned parent=0;for(unsigned j=0;j<P9_PROC_MAX;++j)if(procs[j].state!=FREE && procs[j].state!=ZOMBIE && procs[j].pid==procs[i].ppid){parent=1;break;}
        if(!parent)procs[i].ppid=1;
    }
    for(unsigned i=0;i<P9_PROC_MAX;++i)if(procs[i].state==ZOMBIE){
        if(!procs[i].notified){notify_child(&procs[i],0);procs[i].notified=1;}
        unsigned parent=P9_PROC_MAX;
        for(unsigned j=0;j<P9_PROC_MAX;++j)if(procs[j].state!=FREE && procs[j].state!=ZOMBIE && procs[j].pid==procs[i].ppid){parent=j;break;}
        if(parent==P9_PROC_MAX){procs[i].state=FREE;continue;}
        if(procs[parent].state==WAIT_RUN && procs[parent].wait_child==procs[i].pid){
            unsigned r=procs[i].result;procs[parent].frame.rax=(r&255)?128+(r&255):r>>8;
            procs[parent].child_ns+=procs[i].run_ns+procs[i].child_ns;procs[parent].state=READY;procs[i].state=FREE;
        }
    }
}
/* Signal context stays supervisor-owned; only the return address is user-visible. */
static int deliver_signal(struct process *p){
    uint32_t ready=p->pending&~p->sigmask;
    if(p->in_handler)ready&=P9_SIGUNMASKABLE;
    if(ready&P9_SIGBIT(SIGKILL))return SIGKILL;
    while(ready){unsigned sig=(unsigned)__builtin_ctz(ready)+1;uint32_t bit=P9_SIGBIT(sig);ready&=~bit;p->pending&=~bit;
        struct p9_sigaction a=p->actions[sig];if(a.handler==1 || (!a.handler&&(sig==SIGCHLD||sig==SIGWINCH||sig==SIGCONT)))continue;
        if(!a.handler&&(sig==SIGSTOP||sig==SIGTSTP||sig==SIGTTIN||sig==SIGTTOU)){p->stop_sig=sig;p->stop_report=1;p->cont_report=0;p->stopped_from=READY;p->state=STOPPED;notify_child(p,1);return -1;}
        if(!a.handler)return (int)sig;
        if(p->frame.rsp<USER_BASE+136||!user_exec(a.handler)||!user_exec(a.restorer))return SIGSEGV;
        uint64_t sp=((p->frame.rsp-128)&~UINT64_C(15))-8;
        if(!user_access(sp,8,PTE_W))return SIGSEGV;
        uint64_t pa=leaves[(sp-USER_BASE)/PAGE_SIZE]&UINT64_C(0x000ffffffffff000);
        if(!vm_map(VM_BASE,pa,VM_WRITE))return SIGSEGV;
        *(uint64_t *)(uintptr_t)(VM_BASE+(sp&(PAGE_SIZE-1)))=a.restorer;
        if(!vm_unmap(VM_BASE))halt();
        p->interrupted=p->frame;p->interrupted_polling=p->polling;p->interrupted_deadline=p->poll_deadline;p->polling=0;
        if(p->retrying&&!(a.flags&SA_RESTART)){p->interrupted.rip+=2;p->interrupted.rax=(uint64_t)-4;p->interrupted_polling=0;}
        for(unsigned j=0;j<sizeof(p->fp);++j)p->interrupted_fp[j]=p->fp[j];
        p->oldmask=p->suspended?p->suspend_mask:p->sigmask;
        if(p->suspended){p->suspended=0;p->interrupted.rip=p->frame.rip+2;p->interrupted.rax=(uint64_t)-4;}
        p->sigmask|=a.mask|bit;p->sigmask&=~P9_SIGUNMASKABLE;p->in_handler=1;
        p->frame.rip=a.handler;p->frame.rsp=sp;p->frame.rdi=sig;return 0;
    }return 0;
}
static void detach_session(struct process *p){
    if(p->pid!=p->sid)return;
    if(console_tty.sid==p->sid)console_tty.sid=console_tty.fg=0;
    for(unsigned i=0;i<SOCK_MAX;++i)if(sockets[i].tty_role==2&&sockets[i].tty.sid==p->sid)sockets[i].tty.sid=sockets[i].tty.fg=0;
}
int user_shell(struct pmm *p,uint32_t flags,uint32_t mode) {
    if(!(flags&P9_BOOT_NX)){klog("user: NX required; shell skipped");return 1;}
    struct user_image im;uint64_t before=p->available;int disk=disk_prepare(p,"/sbin/init",&im);
    if(!disk){if(!cleanup(p)||!elf_user_parse(shell_elf_start,(uintptr_t)shell_elf_end-(uintptr_t)shell_elf_start,&im)||!prepare(p,&im,shell_elf_start)){cleanup(p);return 0;}}
    request.argc=1;request.envc=0;request.args[0][0]='i';request.args[0][1]='n';request.args[0][2]='i';request.args[0][3]='t';request.args[0][4]=0;
    uint64_t sp=start_stack();if(!sp){cleanup(p);return 0;}
    tty_init(&console_tty,0);console_tty.sid=console_tty.fg=1;struct p9_fbinfo fi;if(fb_info(&fi))console_tty.win=(struct winsize){fi.height/20,fi.width/10,fi.width,fi.height};console_pending=-1;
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
        if(console_tty.attr.c_lflag&ISIG){int graphics=0;for(unsigned j=0;j<P9_PROC_MAX;++j)if(live(&procs[j])&&fb_owned(procs[j].pid))graphics=1;if(!graphics)console_feed();}
        uint64_t now=clock_ns();for(unsigned j=0;j<P9_PROC_MAX;++j)if(live(&procs[j])&&procs[j].alarm_deadline&&now>=procs[j].alarm_deadline){procs[j].alarm_deadline=0;queue_signal(&procs[j],SIGALRM);}
        unsigned chosen=P9_PROC_MAX;
        for(unsigned i=1;i<=P9_PROC_MAX;++i){unsigned j=(current_slot+i)%P9_PROC_MAX;if(procs[j].state==READY){chosen=j;break;}}
        if(chosen==P9_PROC_MAX){int waiting=0;for(unsigned j=0;j<P9_PROC_MAX;++j)if(procs[j].state==STOPPED)waiting=1;if(waiting){__asm__ volatile("sti; hlt; cli":::"memory");continue;}break;}
        current_slot=chosen;struct process *cur=&procs[chosen];load_process(cur);cur->state=RUNNING;exited=0;status=255;fault_vector=255;termination_signal=0;request.pending=REQ_NONE;
        int delivery=deliver_signal(cur);
        if(delivery<0){save_process(cur);goto dispatch;}
        cur->retrying=0;
        if(delivery>0)termination_signal=(unsigned)delivery;
        else {if(fpu)__asm__ volatile("fxrstor64 %0"::"m"(cur->fp):"memory");
            uint64_t started=clock_ns();user_resume(&cur->frame,(uintptr_t)user_tables[0]);cur->run_ns+=clock_ns()-started;
            if(fpu)__asm__ volatile("fxsave64 %0":"=m"(cur->fp)::"memory");}
        unsigned op=request.pending;
        if(!op){detach_session(cur);display_drop(current_pid);if(!cleanup(p))halt();close_files();cur->n=0;cur->result=exited?status<<8:termination_signal?termination_signal:fault_vector==6?4:fault_vector==0?8:11;cur->state=ZOMBIE;if(cur->pid==1 && cur->result)good=0;wake_parents();}
        else {
            save_process(cur);cur->state=READY;
            if(op==REQ_FORK || op==REQ_RUN){
                unsigned j=empty_proc();if(j==P9_PROC_MAX){cur->frame.rax=(uint64_t)-11;goto dispatch;}
                struct process *child=&procs[j];unsigned bank=child->bank;copy_page(child,cur,sizeof(*child));child->bank=bank;child->pid=next_pid++;child->ppid=cur->pid;child->n=0;child->state=READY;child->execed=0;child->pending=child->notified=child->stop_report=child->cont_report=child->retrying=child->suspended=0;child->alarm_deadline=0;child->run_ns=child->child_ns=0;
                if(op==REQ_FORK){
                    if(!clone_pages(p,child,cur)){child->state=FREE;cur->frame.rax=(uint64_t)-12;goto dispatch;}
                    child->frame.rax=0;cur->frame.rax=child->pid;
                }else{
                    struct user_image ci;uint64_t csp=0;
                    if(disk_prepare(p,request.path,&ci))csp=start_stack();
                    if(!csp){if(!cleanup(p))halt();child->state=FREE;cur->frame.rax=(uint64_t)-8;goto dispatch;}
                    current_pid=child->pid;ppid=child->ppid;close_exec();save_process(child);new_frame(child,ci.entry,csp);
                    cur->state=WAIT_RUN;cur->wait_child=child->pid;
                }
            }else if(op==REQ_EXEC){
                struct user_image ci;uint64_t csp=0;
                if(disk_prepare(p,request.path,&ci))csp=start_stack();
                if(!csp){if(!cleanup(p))halt();cur->frame.rax=(uint64_t)-8;}
                else {display_drop(cur->pid);release_saved(p,cur);close_exec();save_process(cur);new_frame(cur,ci.entry,csp);}
            }
        }
 dispatch:
        /* Child relationships change on exit, not on every I/O yield. */
        if(procs[0].state==ZOMBIE || procs[0].state==FREE)break;
    }
    scheduler_timer_stop();scheduling=0;active=0;close_files();
    for(unsigned i=0;i<P9_PROC_MAX;++i)if(procs[i].state!=FREE){display_drop(procs[i].pid);release_saved(p,&procs[i]);procs[i].state=FREE;}
    __asm__ volatile("mov %0,%%cr0"::"r"(cr0):"memory");
    __asm__ volatile("mov %0,%%cr4"::"r"(cr4):"memory");
    if(p->available!=before)return 0;
    klog("user: init exited; all physical pages released");return good;
}
