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
static struct {struct fsnode node;uint64_t offset;unsigned used;} files[FD_MAX];
static void close_files(void) {for(unsigned i=0;i<FD_MAX;++i) files[i].used=0;}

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
    clear_tables();close_files();int ok=1;
    while(nowned) if(!pmm_free(p,owned[--nowned])) ok=0;
    return ok;
}
static int prepare(struct pmm *p,const struct user_image *im,const uint8_t *image) {
    clear_tables();
    /* Share supervisor-only kernel mappings; user walks use private low PDPT. */
    const uint64_t *root=(const uint64_t *)0x70000,*pdpt=(const uint64_t *)0x71000;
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
struct syscall_frame {uint64_t r15,r14,r13,r12,r11,r10,r9,r8,rbp,rdi,rsi,rdx,rcx,rbx,rax,rip,cs,rflags,rsp,ss;};
_Static_assert(offsetof(struct syscall_frame,cs)==128,"syscall ABI");
int user_syscall(struct syscall_frame *f) {
    if(!active || (f->cs&3)!=3) halt();
    switch(f->rax) {
    case P9_SYS_EXIT: status=(unsigned)(f->rdi&255);exited=1;return 1;
    case P9_SYS_GETPID: f->rax=current_pid;break;
    case P9_SYS_WRITE:
        if(f->rdi!=1 && f->rdi!=2) {f->rax=(uint64_t)-9;break;}
        if(f->rdx>1024) {f->rax=(uint64_t)-22;break;}
        if(!user_access(f->rsi,f->rdx,0)) {f->rax=(uint64_t)-14;break;}
        console_write((const char *)(uintptr_t)f->rsi,(size_t)f->rdx);f->rax=f->rdx;break;
    case P9_SYS_OPEN: {
        if(f->rsi) {f->rax=(uint64_t)-30;break;}
        if(!rootfs.type) {f->rax=(uint64_t)-2;break;}
        char path[256];unsigned i=0;
        for(;i<sizeof(path);++i) {
            if(!user_access(f->rdi+i,1,0)) break;
            path[i]=*(const char *)(uintptr_t)(f->rdi+i);if(!path[i]) break;
        }
        if(i==sizeof(path)) {f->rax=(uint64_t)-36;break;}
        if(!user_access(f->rdi+i,1,0)) {f->rax=(uint64_t)-14;break;}
        unsigned fd=0;while(fd<FD_MAX && files[fd].used) ++fd;
        if(fd==FD_MAX) {f->rax=(uint64_t)-24;break;}
        struct fsnode node;
        if(!fs_lookup(&rootfs,path,&node) || ((node.mode&FS_TYPE)!=FS_REG && (node.mode&FS_TYPE)!=FS_DIR)) {f->rax=(uint64_t)-2;break;}
        files[fd].node=node;files[fd].offset=0;files[fd].used=1;f->rax=fd+3;break;
    }
    case P9_SYS_CLOSE:
    case P9_SYS_LSEEK:
    case P9_SYS_FSTAT:
    case P9_SYS_READDIR: {
        if(f->rdi<3 || f->rdi>=FD_MAX+3 || !files[f->rdi-3].used) {f->rax=(uint64_t)-9;break;}
        unsigned fd=(unsigned)f->rdi-3;struct fsnode *n=&files[fd].node;
        if(f->rax==P9_SYS_CLOSE) {files[fd].used=0;f->rax=0;break;}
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
        if(f->rdi && (f->rdi<3 || f->rdi>=FD_MAX+3 || !files[f->rdi-3].used)) {f->rax=(uint64_t)-9;break;}
        if(f->rdx>1024) {f->rax=(uint64_t)-22;break;}
        if(!user_access(f->rsi,f->rdx,PTE_W)) {f->rax=(uint64_t)-14;break;}
        if(!f->rdx) {f->rax=0;break;}
        if(!f->rdi) {*(volatile uint8_t *)(uintptr_t)f->rsi=(uint8_t)console_getchar();f->rax=1;break;}
        {
            unsigned fd=(unsigned)f->rdi-3;struct fsnode *n=&files[fd].node;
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
    case P9_SYS_ISATTY: f->rax=f->rdi<=2?1:(f->rdi>=3 && f->rdi<FD_MAX+3 && files[f->rdi-3].used?0:(uint64_t)-9);break;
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
        current_pmm=p;current_pid=1;active=1;exited=0;status=255;fault_vector=255;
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

int user_shell(struct pmm *p,uint32_t flags,uint32_t mode) {
    if(!(flags&P9_BOOT_NX)) {klog("user: NX required; shell skipped");return 1;}
    struct user_image im;uint64_t before=p->available;
    if(!elf_user_parse(shell_elf_start,(uintptr_t)shell_elf_end-(uintptr_t)shell_elf_start,&im)) return 0;
    if(!prepare(p,&im,shell_elf_start)) {cleanup(p);return 0;}
    current_pmm=p;current_pid=2;boot_mode=mode;active=1;exited=0;status=255;fault_vector=255;
    uint64_t cr0;__asm__ volatile("mov %%cr0,%0":"=r"(cr0));
    __asm__ volatile("mov %0,%%cr0"::"r"(cr0|8):"memory");
    klog("user: starting native bootstrap shell (pid 2)");
    user_enter(im.entry,USER_TOP,(uintptr_t)user_tables[0],0);
    __asm__ volatile("mov %0,%%cr0"::"r"(cr0):"memory");
    active=0;
    if(!cleanup(p) || p->available!=before) return 0;
    if(!exited || status || fault_vector!=255) {klog("user: shell failed (status %u, fault %u)",status,fault_vector);return 0;}
    klog("user: shell exited; all physical pages released");return 1;
}
