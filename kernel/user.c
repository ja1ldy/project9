/* SPDX-License-Identifier: ISC */
#include "p9.h"
#include "user.h"
#include "syscall.h"
#include "storage.h"
#define NX (UINT64_C(1)<<63)
#define PTE_U 4u
#define PTE_P 1u
#define PTE_W 2u
static uint64_t user_tables[4][512] __attribute__((aligned(4096)));
static unsigned char syscall_stack[12288] __attribute__((aligned(4096)));
static uint64_t owned[USER_PAGE_MAX];
static unsigned nowned,active,exited,status,fault_vector;
extern const uint8_t user_elf_start[],user_elf_end[],shell_elf_start[],shell_elf_end[];
static struct pmm *current_pmm;
static unsigned current_pid,boot_mode;
#define FD_MAX 8u
#define DESC_MAX 16u
struct openfile {struct fsnode node;uint64_t offset;};
static struct openfile files[FD_MAX];
static unsigned char desc[DESC_MAX];
#define RUN_DEPTH 4u
static unsigned depth,next_pid;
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
    for(unsigned i=0;i<4;++i) for(unsigned j=0;j<512;++j) user_tables[i][j]=0;
}
static int load_page(struct pmm *p,uint64_t va,const uint8_t *src,size_t n,unsigned flags) {
    unsigned slot=(unsigned)((va-USER_BASE)/PAGE_SIZE);
    if(slot>=512 || n>PAGE_SIZE || nowned>=USER_PAGE_MAX || user_tables[3][slot]) return 0;
    uint64_t pa=pmm_alloc(p,0,UINT64_MAX);if(!pa) return 0;
    if(!vm_map(VM_BASE,pa,VM_WRITE)) {pmm_free(p,pa);return 0;}
    volatile uint8_t *dst=(volatile uint8_t *)(uintptr_t)VM_BASE;
    for(size_t i=0;i<PAGE_SIZE;++i) dst[i]=i<n?src[i]:0;
    if(!vm_unmap(VM_BASE)) halt();
    owned[nowned++]=pa;
    user_tables[3][slot]=pa|PTE_P|PTE_U|((flags&2)?PTE_W:0)|((flags&1)?0:NX);
    return 1;
}
static int cleanup(struct pmm *p) {
    clear_tables();int ok=1;
    while(nowned) if(!pmm_free(p,owned[--nowned])) ok=0;
    return ok;
}
static int prepare(struct pmm *p,const struct user_image *im,const uint8_t *image) {
    clear_tables();
    /* Share supervisor-only kernel mappings; user walks use private low PDPT. */
    const uint64_t *root=(const uint64_t *)0x74000,*pdpt=(const uint64_t *)0x75000;
    for(unsigned i=1;i<512;++i) user_tables[0][i]=root[i];
    user_tables[0][0]=(uintptr_t)user_tables[1]|7;
    for(unsigned i=0;i<512;++i) user_tables[1][i]=pdpt[i]&~UINT64_C(4);
    user_tables[1][1]=(uintptr_t)user_tables[2]|7;
    user_tables[2][0]=(uintptr_t)user_tables[3]|7;
    for(unsigned i=0;i<im->count;++i) {
        const struct user_segment *s=&im->seg[i];
        for(uint64_t off=0;off<s->memsz;off+=PAGE_SIZE) {
            size_t n=off<s->filesz?(size_t)(s->filesz-off):0;
            if(n>PAGE_SIZE) n=PAGE_SIZE;
            if(!load_page(p,s->va+off,n?image+s->offset+off:0,n,s->flags)) return 0;
        }
    }
    return load_page(p,USER_STACK,0,0,6) && load_page(p,USER_STACK+PAGE_SIZE,0,0,6);
}
static int user_access(uint64_t va,uint64_t n,unsigned write) {
    if(!n) return 1;
    if(va<USER_BASE || va>=USER_TOP || n>USER_TOP-va) return 0;
    unsigned first=(unsigned)((va-USER_BASE)/PAGE_SIZE),last=(unsigned)((va+n-1-USER_BASE)/PAGE_SIZE);
    for(unsigned i=first;i<=last;++i) if((user_tables[3][i]&(5|write))!=(5|write)) return 0;
    return 1;
}
static int copystr(uint64_t va,char *out,unsigned cap) {for(unsigned i=0;i<cap;++i) {if(!user_access(va+i,1,0)) return 0;out[i]=*(const char *)(uintptr_t)(va+i);if(!out[i]) return 1;}return 0;}
struct syscall_frame {uint64_t r15,r14,r13,r12,r11,r10,r9,r8,rbp,rdi,rsi,rdx,rcx,rbx,rax,rip,cs,rflags,rsp,ss;};
_Static_assert(offsetof(struct syscall_frame,cs)==128,"syscall ABI");
struct suspended {
    struct syscall_frame frame;
    uint64_t leaf[USER_PAGE_MAX],owned[USER_PAGE_MAX];
    unsigned slot[USER_PAGE_MAX],n,pid;
    unsigned char desc[DESC_MAX];
    char cwd[256];
};
static struct suspended parents[RUN_DEPTH];
static int busy(unsigned id) {
    for(unsigned i=0;i<DESC_MAX;++i) if(desc[i]==id) return 1;
    for(unsigned d=0;d<depth;++d)
        for(unsigned i=0;i<DESC_MAX;++i) if(parents[d].desc[i]==id) return 1;
    return 0;
}
static struct {char path[256],args[16][128],env[8][128];unsigned argc,envc,pending;} request;
extern void user_resume(const struct syscall_frame *,uint64_t);
static int copyvec(uint64_t v,char a[][128],unsigned cap,unsigned *count) {
    *count=0;if(!v) return 1;
    for(unsigned i=0;i<=cap;++i) {if(!user_access(v+i*8,8,0)) return 0;uint64_t p=*(const uint64_t *)(uintptr_t)(v+i*8);if(!p) return 1;if(i==cap || !copystr(p,a[i],128)) return 0;++*count;}return 0;
}
int user_syscall(struct syscall_frame *f) {
    if(!active || (f->cs&3)!=3) halt();
    switch(f->rax) {
    case P9_SYS_EXIT: status=(unsigned)(f->rdi&255);exited=1;return 1;
    case P9_SYS_GETPID: f->rax=current_pid;break;
    case P9_SYS_WRITE:
        if(descriptor(f->rdi)!=2 && descriptor(f->rdi)!=3) {f->rax=(uint64_t)-9;break;}
        if(f->rdx>1024) {f->rax=(uint64_t)-22;break;}
        if(!user_access(f->rsi,f->rdx,0)) {f->rax=(uint64_t)-14;break;}
        console_write((const char *)(uintptr_t)f->rsi,(size_t)f->rdx);f->rax=f->rdx;break;
    case P9_SYS_OPEN: {
        if(f->rsi) {f->rax=(uint64_t)-30;break;}
        if(!rootfs.type) {f->rax=(uint64_t)-2;break;}
        char raw[256],path[256];if(!copystr(f->rdi,raw,sizeof(raw))) {f->rax=(uint64_t)-14;break;}
        unsigned fd=slot(),id=4;while(id<FD_MAX+4 && busy(id)) ++id;
        if(fd==DESC_MAX || id==FD_MAX+4) {f->rax=(uint64_t)-24;break;}
        struct fsnode node;
        if(!path_join(raw,path) || !fs_lookup(&rootfs,path,&node) || ((node.mode&FS_TYPE)!=FS_REG && (node.mode&FS_TYPE)!=FS_DIR)) {f->rax=(uint64_t)-2;break;}
        files[id-4].node=node;files[id-4].offset=0;desc[fd]=id;f->rax=fd;break;
    }
    case P9_SYS_RUN: {
        if(depth==RUN_DEPTH || current_pid==1) {f->rax=(uint64_t)-11;break;}
        char raw[256];if(!copystr(f->rdi,raw,sizeof(raw)) || !path_join(raw,request.path) || !copyvec(f->rsi,request.args,16,&request.argc) || !copyvec(f->rdx,request.env,8,&request.envc) || !request.argc) {f->rax=(uint64_t)-22;break;}
        parents[depth].frame=*f;request.pending=1;return 1;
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
        if(id<4) {
            if(f->rax==P9_SYS_FSTAT) {if(!user_access(f->rsi,sizeof(struct p9_stat),PTE_W)) {f->rax=(uint64_t)-14;break;} *(struct p9_stat *)(uintptr_t)f->rsi=(struct p9_stat){0,0020000|0600,0};f->rax=0;break;}
            f->rax=(uint64_t)-29;break;
        }
        unsigned fd=id-4;struct fsnode *n=&files[fd].node;
        if(f->rax==P9_SYS_LSEEK) {
            if(f->rdx || f->rsi>n->size || (n->mode&FS_TYPE)!=FS_REG) {f->rax=(uint64_t)-22;break;}
            files[fd].offset=f->rsi;f->rax=f->rsi;break;
        }
        if(f->rax==P9_SYS_FSTAT) {
            if(!user_access(f->rsi,sizeof(struct p9_stat),PTE_W)) {f->rax=(uint64_t)-14;break;}
            struct p9_stat st={n->size,n->mode,n->ino};
            *(struct p9_stat *)(uintptr_t)f->rsi=st;f->rax=0;break;
        }
        if(!user_access(f->rsi,sizeof(struct p9_dirent),PTE_W)) {f->rax=(uint64_t)-14;break;}
        struct fsdent dent;int result=fs_next(&rootfs,n,&files[fd].offset,&dent);
        if(result==1) {
            struct p9_dirent *out=(struct p9_dirent *)(uintptr_t)f->rsi;out->ino=dent.ino;
            unsigned i=0;for(;dent.name[i];++i) out->name[i]=dent.name[i];for(;i<sizeof(out->name);++i) out->name[i]=0;
        }
        f->rax=result<0?(uint64_t)-5:(uint64_t)result;break;
    }
    case P9_SYS_READ:
        if(!descriptor(f->rdi) || (descriptor(f->rdi)>1 && descriptor(f->rdi)<4)) {f->rax=(uint64_t)-9;break;}
        if(f->rdx>1024) {f->rax=(uint64_t)-22;break;}
        if(!user_access(f->rsi,f->rdx,PTE_W)) {f->rax=(uint64_t)-14;break;}
        if(!f->rdx) {f->rax=0;break;}
        if(descriptor(f->rdi)==1) {*(volatile uint8_t *)(uintptr_t)f->rsi=(uint8_t)console_getchar();f->rax=1;break;}
        {
            unsigned fd=descriptor(f->rdi)-4;struct fsnode *n=&files[fd].node;
            if((n->mode&FS_TYPE)!=FS_REG) {f->rax=(uint64_t)-21;break;}
            uint64_t count=n->size-files[fd].offset;if(count>f->rdx) count=f->rdx;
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
    case P9_SYS_ISATTY: f->rax=descriptor(f->rdi)?(descriptor(f->rdi)<4):(uint64_t)-9;break;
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
        if(user_tables[3][(USER_LIMIT-USER_BASE)/PAGE_SIZE]) {cleanup(p);return 0;}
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
#define IMAGE_PAGES 8u
static int disk_prepare(struct pmm *p,const char *path,struct user_image *im) {
    struct fsnode n;if(!fs_lookup(&rootfs,path,&n) || (n.mode&FS_TYPE)!=FS_REG || !(n.mode&0111) || !n.size || n.size>IMAGE_PAGES*PAGE_SIZE) return 0;
    uint64_t pages[IMAGE_PAGES];unsigned count=0;int ok=0;
    while(count<(n.size+PAGE_SIZE-1)/PAGE_SIZE) {uint64_t pa=pmm_alloc(p,0,UINT64_MAX);if(!pa) goto done;if(!vm_map(IMAGE_VA+count*PAGE_SIZE,pa,VM_WRITE)) {pmm_free(p,pa);goto done;}pages[count++]=pa;}
    if(fs_read(&rootfs,&n,0,(void *)(uintptr_t)IMAGE_VA,n.size) && elf_user_parse((void *)(uintptr_t)IMAGE_VA,n.size,im)) ok=prepare(p,im,(void *)(uintptr_t)IMAGE_VA);
 done:
    while(count) {--count;if(!vm_unmap(IMAGE_VA+count*PAGE_SIZE) || !pmm_free(p,pages[count])) halt();}return ok;
}
static uint64_t start_stack(void) {
    uint64_t pa=user_tables[3][511]&UINT64_C(0x000ffffffffff000);
    if(!vm_map(VM_BASE,pa,VM_WRITE)) return 0;
    uint8_t *b=(uint8_t *)(uintptr_t)VM_BASE;unsigned pos=4096;uint64_t av[16],ev[8];
    for(unsigned group=0;group<2;++group) {unsigned n=group?request.envc:request.argc;for(unsigned i=0;i<n;++i) {const char *s=group?request.env[i]:request.args[i];unsigned len=0;while(s[len]) ++len;++len;pos-=len;for(unsigned j=0;j<len;++j)b[pos+j]=s[j];(group?ev:av)[i]=USER_TOP-4096+pos;}}
    unsigned words=1+request.argc+1+request.envc+1+2;pos=(pos-words*8)&~15u;uint64_t *v=(uint64_t *)(void *)(b+pos);*v++=request.argc;for(unsigned i=0;i<request.argc;++i)*v++=av[i];*v++=0;for(unsigned i=0;i<request.envc;++i)*v++=ev[i];*v++=0;*v++=0;*v=0;
    if(!vm_unmap(VM_BASE)) halt();
    return USER_TOP-4096+pos;
}
/* the dispatcher switches address spaces only on the kernel stack */
static void suspend_parent(void) {
    struct suspended *s=&parents[depth];
    s->n=0;s->pid=current_pid;
    for(unsigned i=0;i<512;++i) if(user_tables[3][i]) {
        if(s->n==USER_PAGE_MAX) halt();
        s->slot[s->n]=i;s->leaf[s->n++]=user_tables[3][i];
    }
    if(s->n!=nowned) halt();
    for(unsigned i=0;i<nowned;++i) s->owned[i]=owned[i];
    for(unsigned i=0;i<DESC_MAX;++i) s->desc[i]=desc[i];
    for(unsigned i=0;i<256;++i) s->cwd[i]=cwd[i];
    nowned=0;++depth;
}
static void resume_parent(struct pmm *p,long result) {
    if(!cleanup(p)) halt();
    struct suspended *s=&parents[--depth];
    const uint64_t *root=(const uint64_t *)0x74000,*pdpt=(const uint64_t *)0x75000;
    for(unsigned i=1;i<512;++i) user_tables[0][i]=root[i];
    user_tables[0][0]=(uintptr_t)user_tables[1]|7;
    for(unsigned i=0;i<512;++i) user_tables[1][i]=pdpt[i]&~UINT64_C(4);
    user_tables[1][1]=(uintptr_t)user_tables[2]|7;user_tables[2][0]=(uintptr_t)user_tables[3]|7;
    for(unsigned i=0;i<s->n;++i) {user_tables[3][s->slot[i]]=s->leaf[i];owned[i]=s->owned[i];}
    nowned=s->n;
    for(unsigned i=0;i<DESC_MAX;++i) desc[i]=s->desc[i];
    for(unsigned i=0;i<256;++i) cwd[i]=s->cwd[i];
    current_pid=s->pid;exited=0;status=255;fault_vector=255;
    s->frame.rax=(uint64_t)result;
    user_resume(&s->frame,(uintptr_t)user_tables[0]);
}
int user_shell(struct pmm *p,uint32_t flags,uint32_t mode) {
    if(!(flags&P9_BOOT_NX)) {klog("user: NX required; shell skipped");return 1;}
    struct user_image im;uint64_t before=p->available;int disk=disk_prepare(p,"/bin/sh",&im);
    if(!disk) {if(!cleanup(p) || !elf_user_parse(shell_elf_start,(uintptr_t)shell_elf_end-(uintptr_t)shell_elf_start,&im) || !prepare(p,&im,shell_elf_start)) {cleanup(p);return 0;}}
    request.argc=1;request.envc=0;request.args[0][0]='s';request.args[0][1]='h';request.args[0][2]=0;
    uint64_t sp=start_stack();if(!sp) {cleanup(p);return 0;}
    init_files();depth=0;next_pid=3;request.pending=0;current_pmm=p;current_pid=2;boot_mode=mode;active=1;exited=0;status=255;fault_vector=255;
    uint64_t cr0;__asm__ volatile("mov %%cr0,%0":"=r"(cr0));__asm__ volatile("mov %0,%%cr0"::"r"(cr0|8):"memory");
    klog("user: starting %s shell (pid 2)",disk?"/bin/sh":"recovery");
    user_enter(im.entry,sp,(uintptr_t)user_tables[0],0);
    while(request.pending || depth) {
        if(request.pending) {
            request.pending=0;suspend_parent();
            struct user_image child_image;
            if(!disk_prepare(p,request.path,&child_image)) {resume_parent(p,-8);continue;}
            uint64_t child_sp=start_stack();
            if(!child_sp) {resume_parent(p,-12);continue;}
            current_pid=next_pid++;exited=0;status=255;fault_vector=255;
            user_enter(child_image.entry,child_sp,(uintptr_t)user_tables[0],0);
        } else resume_parent(p,exited?(long)status:128+(long)fault_vector);
    }
    __asm__ volatile("mov %0,%%cr0"::"r"(cr0):"memory");active=0;close_files();
    if(!cleanup(p) || p->available!=before) return 0;
    if(!exited || status || fault_vector!=255) {klog("user: shell failed (status %u, fault %u)",status,fault_vector);return 0;}
    klog("user: shell exited; all physical pages released");return 1;
}
