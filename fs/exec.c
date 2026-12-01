/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "types.h"
#include "p9abi.h"
#include "param.h"
#include "memlayout.h"
#include "mmu.h"
#include "proc.h"
#include "defs.h"
#include "x86.h"
#include "elf.h"
#include "stat.h"
#include "mode.h"
#include "fs.h"
#include "spinlock.h"
#include "sleeplock.h"
#include "file.h"
#include "unveil.h"
#include "exec_layout.h"
#include "disk.h"
#define P9_RANDOM_KERNEL
#include "random.h"


static int execimage(char*, char**, char**, int, int);

// an interpreter must be an executable in its own right
static int
shebang(char *line, char *path, char **argv, char **envp)
{
  char *name, *option = 0, *p;
  char *args[MAXARG+1];
  int count = 0, i;

  p = line + 2;
  while(*p == ' ' || *p == '\t')
    p++;
  name = p;
  while(*p && *p != '\n' && *p != '\r' && *p != ' ' && *p != '\t')
    p++;
  if(*name != '/' || p == name)
    return -1;
  if(*p == ' ' || *p == '\t'){
    *p++ = 0;
    while(*p == ' ' || *p == '\t')
      p++;
    if(*p && *p != '\r' && *p != '\n'){
      option = p;
      while(*p && *p != '\r' && *p != '\n')
        p++;
      while(p > option && (p[-1] == ' ' || p[-1] == '\t'))
        p--;
    }
  }
  *p = 0;
  args[count++] = name;
  if(option)
    args[count++] = option;
  args[count++] = path;
  for(i = argv[0] ? 1 : 0; argv[i]; i++){
    if(count == MAXARG)
      return -1;
    args[count++] = argv[i];
  }
  args[count] = 0;
  return execimage(name, args, envp, 0, 0);
}

// copy one vector downward onto the new stack and record its addresses
static int
pushvector(pde_t *pgdir, uint *sp, uint bottom, char **items, uint *addrs)
{
  uint count, bytes;

  for(count = 0; items[count]; count++){
    bytes = strlen(items[count]) + 1;
    if(((bytes + 3) & ~3) > *sp - bottom)
      return -1;
    *sp = (*sp - bytes) & ~3;
    if(copyout(pgdir, *sp, items[count], bytes) < 0)
      return -1;
    addrs[count] = *sp;
  }
  addrs[count] = 0;
  return count;
}

struct image_file { uint offset, size; };

struct image {
  struct image_file file;
  uint entry, phoff, phnum, phsize;
};

static int
slice_read(struct inode *ip, struct image_file f, uint off, void *dst, uint count)
{
  return off <= f.size && count <= f.size-off &&
         readi(ip, dst, f.offset+off, count) == (int)count;
}

static int
image_header(struct inode *ip, struct image *image)
{
  uchar ident[7];
  struct image_file file = {0, ip->size};
  if(!slice_read(ip, file, 0, ident, sizeof(ident)) ||
     memcmp(ident, "\177ELF", 4) || ident[4] != 1 ||
     ident[5] != 1 || ident[6] != 1)
    return 0;
  image->file = file;
  if(ident[4] == 1){
    struct elfhdr elf;
    if(!slice_read(ip, file, 0, &elf, sizeof(elf)) ||
       elf.machine != 3 || elf.type != 2 || elf.version != 1 ||
       elf.ehsize != sizeof(elf) || elf.phentsize != sizeof(struct proghdr) ||
       elf.phoff < sizeof(elf))
      return 0;
    image->entry = elf.entry;
    image->phoff = elf.phoff;
    image->phnum = elf.phnum;
    image->phsize = elf.phentsize;
  } else {
    return 0;
  }
  return image->phoff <= file.size && image->phnum <= (file.size-image->phoff) / image->phsize;
}

static int
image_segment(struct inode *ip, const struct image *image, uint off, struct proghdr *ph)
{
  return slice_read(ip, image->file, off, ph, sizeof(*ph));
}

static int
copy_stack(pde_t *pgdir, uint *stack, uint bottom, char **argv, char **envp )
{
  uint cells[4+MAXARG+1+MAXENV+1], sp = *stack;
  uint base = 4, framesize, envbase;
  int argc, envc;

  argc = pushvector(pgdir, &sp, bottom, argv, cells + base);
  if(argc < 0)
    return 0;
  envbase = base + argc + 1;
  envc = pushvector(pgdir, &sp, bottom, envp, cells + envbase);
  if(envc < 0)
    return 0;

  {
    framesize = (envbase + envc + 1) * sizeof(uint);
    if(framesize > sp - bottom)
      return 0;
    sp -= framesize;
    cells[0] = 0xffffffff;
    cells[1] = argc;
    cells[2] = sp + 4 * sizeof(uint);
    cells[3] = sp + envbase * sizeof(uint);
    if(copyout(pgdir, sp, cells, framesize) < 0)
      return 0;
  }
  *stack = sp;
  return 1;
}

struct inode *
trustedpath(const char *path)
{
  struct inode *ip, *next;
  char name[P9_NAME_BUFSIZE];
  const char *s;
  uint n;

  if(*path++ != '/') return 0;
  ip = nameinofollow("/");
  while(ip){
    ilock(ip);
    if(ip->dev != ROOTDEV || ip->uid || (ip->mode & 0022) ||
       (ip->flags & (I_SYMLINK | I_SHADOW))){
      iunlockput(ip);
      return 0;
    }
    if(!*path){
      iunlock(ip);
      return ip;
    }
    if(ip->type != T_DIR){
      iunlockput(ip);
      return 0;
    }
    s = path;
    while(*path && *path != '/') path++;
    n = path-s;
    if(!n || n > P9_NAME_MAX || (n == 1 && s[0] == '.') ||
       (n == 2 && s[0] == '.' && s[1] == '.') || (*path && !path[1])){
      iunlockput(ip);
      return 0;
    }
    memmove(name, s, n);
    name[n] = 0;
    next = dirlookup(ip, name, 0);
    iunlockput(ip);
    ip = next;
    if(*path) path++;
  }
  return 0;
}

static int
execimage(char *path, char **argv, char **envp, int scripts, int elevate)
{
  char *s, *last;
  int i, n, entry_ok = 0, error = -1;
  uint off;
  uint sz, sp, bottom, magic, guard, gap;
  uint entropy[2];
  char script[128];
  struct image image = {0};
  struct inode *ip, *rootdir = 0;
  struct proghdr ph;
  pde_t *pgdir = 0, *oldpgdir;
  struct proc *curproc = myproc();

  begin_op();

  if((ip = elevate ? trustedpath(path) : namei(path)) == 0){
    end_op();
    // let the shell report a command it cannot find
    return curproc->unveiled ? -P9_EACCES : -1;
  }
  ilock(ip);
  if(disknoexec(ip->dev) || !unveilperm(curproc, ip, M_EXEC)){
    error = -P9_EACCES;
    goto bad;
  }
  if(ip->type != T_FILE || (elevate ?
     (ip->uid || (ip->mode & 0022) || !(ip->mode & 0111) ||
      (ip->flags & (I_SYMLINK | I_SHADOW))) : !inodeaccess(ip, M_EXEC)))
    goto bad;

  n = readi(ip, (char*)&magic, 0, sizeof(magic));
  if(n != sizeof(magic) || magic != ELF_MAGIC){
    if(!scripts)
      goto bad;
    error = -P9_ENOEXEC;
    if(n < 2)
      goto bad;
    n = readi(ip, script, 0, sizeof(script) - 1);
    if(n < 2 || script[0] != '#' || script[1] != '!')
      goto bad;
    script[n] = 0;
    for(i = 2; i < n && script[i] && script[i] != '\n'; i++)
      ;
    if((i == n && n == sizeof(script) - 1) || (!script[i] && i < n))
      goto bad;
    iunlockput(ip);
    end_op();
    return shebang(script, path, argv, envp);
  }

  if(!image_header(ip, &image))
    goto bad;

  if((pgdir = setupkvm()) == 0)
    goto bad;

  // load program into memory
  sz = 0;
  for(i=0, off=image.phoff; i<image.phnum; i++, off+=image.phsize){
    if(!image_segment(ip, &image, off, &ph))
      goto bad;
    if(ph.type == ELF_PROG_INTERP || ph.type == ELF_PROG_DYNAMIC)
      goto bad;
    if(ph.type != ELF_PROG_LOAD)
      continue;
    if(ph.memsz < ph.filesz)
      goto bad;
    if(!ph.memsz)
      continue;
    if(ph.vaddr < sz || ph.vaddr % PGSIZE ||
       ph.vaddr >= FILEMAP_BASE || ph.memsz >= FILEMAP_BASE - ph.vaddr ||
       ph.off > image.file.size || ph.filesz > image.file.size - ph.off)
      goto bad;
    if((ph.flags & ELF_PROG_FLAG_EXEC) &&
       image.entry >= ph.vaddr && image.entry - ph.vaddr < ph.filesz)
      entry_ok = 1;
    if((sz = allocuvm(pgdir, sz, ph.vaddr + ph.memsz)) == 0)
      goto bad;
    if(loaduvm(pgdir, (char*)(uptr)ph.vaddr, ip, image.file.offset + ph.off, ph.filesz) < 0)
      goto bad;
    if(!(ph.flags & ELF_PROG_FLAG_WRITE))
      userreadonly(pgdir, ph.vaddr, ph.vaddr + ph.memsz);
  }
  if(!entry_ok)
    goto bad;
  iunlockput(ip);
  end_op();
  ip = 0;
  if(elevate){
    begin_op();
    rootdir = trustedpath("/");
    end_op();
    if(!rootdir) goto bad;
  }

  // leave the randomized gap unmapped so it consumes no physical pages
  sz = PGROUNDUP(sz);
  gap = 0;
  guard = EXEC_GUARD_FALLBACK;
  if(randombytes(entropy, sizeof entropy) == 0){
    gap = execstackgap(sz, entropy[0]);
    guard = execguard(entropy[1]);
  }
  if(sz >= FILEMAP_BASE - (USTACKPAGES + 1) * PGSIZE)
    goto bad;
  sz += gap;
  if((sz = allocuvm(pgdir, sz, sz + (USTACKPAGES + 1) * PGSIZE)) == 0)
    goto bad;
  clearpteu(pgdir, (char*)(uptr)(sz - (USTACKPAGES + 1) * PGSIZE));
  sp = sz;
  // keep arguments and environment within the top page
  bottom = sz - PGSIZE;

  if(!copy_stack(pgdir, &sp, bottom, argv, envp))
    goto bad;

  // save program name for debugging
  for(last=s=path; *s; s++)
    if(*s == '/')
      last = s+1;
  char *page = uva2ka(pgdir, (char*)(uptr)bottom);
  if(!page)
    goto bad;
  uint *frame = (uint*)(page + sp - bottom);
  char *savedargv[MAXARG+1];
  for(i = 0; i < frame[1]; i++){
    uint start = frame[4+i] - bottom;
    uint pos = start;
    while(pos < PGSIZE && page[pos])
      pos++;
    if(pos == PGSIZE || start >= PGSIZE)
      goto bad;
    savedargv[i] = page + start;
  }
  savedargv[i] = 0;
  setprocimage(last, savedargv);

  // replace the old address space once the new image is ready
  fbunmapuser(curproc);
  oldpgdir = curproc->pgdir;
  curproc->pgdir = pgdir;
  private_reset(curproc);
  curproc->heapbase = curproc->sz = sz;
  ttyrestore();
  signalexec();
  if(curproc->pledged)
    curproc->promises &= curproc->execpromises;
  if(curproc->unveiled)
    curproc->unveillocked = 1;
  if(elevate){
    struct inode *oldcwd = curproc->cwd;
    curproc->cwd = rootdir;
    rootdir = 0;
    begin_op();
    iput(oldcwd);
    end_op();
    procrootexec();
  }
  fpuexec();
  memset(curproc->tf, 0, sizeof(*curproc->tf));
  curproc->tf->cs = (SEG_UCODE << 3) | DPL_USER;
  curproc->tf->ss = (SEG_UDATA << 3) | DPL_USER;
  curproc->tf->ds = curproc->tf->es = curproc->tf->ss;
  curproc->tf->edx = guard;
  curproc->tf->eip = image.entry;
  curproc->tf->esp = sp;
  curproc->tf->eflags = FL_IF | 2;
  switchuvm(curproc);
  freevm(oldpgdir);
  // keep descriptors intact until the new image is committed
  for(int fd = 0; fd < curproc->fdcap; fd++){
    if(((elevate && fd >= 3) || (curproc->closeexec[fd / 32] & (1U << (fd % 32)))) && curproc->ofile[fd]){
      struct file *f = curproc->ofile[fd];
      curproc->ofile[fd] = 0;
      fileclose(f);
    }
  }
  memset(curproc->closeexec, 0, sizeof(curproc->closeexec));
  return 0;

 bad:
  if(rootdir){
    begin_op();
    iput(rootdir);
    end_op();
  }
  if(pgdir)
    freevm(pgdir);
  if(ip){
    iunlockput(ip);
    end_op();
  }
  return error;
}

int
execve(char *path, char **argv, char **envp)
{
  return execimage(path, argv, envp, 1, 0);
}

int
execroot(char *path, char **argv)
{
  char *env[] = {"PATH=/bin:/usr/bin:/usr/X11/bin", "HOME=/root",
                 "USER=root", "LOGNAME=root", "SHELL=/bin/pksh",
                 "TERM=project9", 0};
  return execimage(path, argv, env, 0, 1);
}
