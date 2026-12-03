/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

// check syscall arguments before passing them to the file and inode code

#include "types.h"
#include "local.h"
#include "memlayout.h"
#include "defs.h"
#include "param.h"
#include "stat.h"
#include "mode.h"
#include "mmu.h"
#include "proc.h"
#include "fs.h"
#include "spinlock.h"
#include "sleeplock.h"
#include "file.h"
#include "fcntl.h"
#include "tty.h"
#include "devices.h"
#include "gm45.h"
#include "disk.h"
#include "ioctl.h"
#include "netdev.h"
#include "ip4kern.h"
#include "p9abi.h"
#include "p9records.h"
#include "ext2.h"
#include "vfs.h"
#include "usbhost.h"
#include "syscall.h"

static int
isext2(struct inode *ip)
{
#ifdef P9_LEGACY_ROOT
  return ip->dev == EXT2DEV;
#else
  (void)ip;
  return 1;
#endif
}

static int
maywrite(struct inode *ip)
{
  return ip->type && (ip->type != T_DIR || ip->nlink) && (!isext2(ip) || vfs_ops(ip->dev)->writable(ip));
}

static int
trailing_slash(const char *path)
{
  uint n = strlen(path);

  return n && path[n-1] == '/';
}

// look up the file descriptor passed as the nth syscall argument
static int
argfd(int n, int *pfd, struct file **pf)
{
  int fd;
  struct file *f;

  if(argint(n, &fd) < 0)
    return -1;
  if(fd < 0 || fd >= myproc()->fdcap || (f=myproc()->ofile[fd]) == 0)
    return -1;
  if(pfd)
    *pfd = fd;
  if(pf)
    *pf = f;
  return 0;
}

// install the file in a free descriptor slot and take over its reference
static int
fdallocfrom(struct file *f, int start)
{
  int fd;
  struct proc *curproc = myproc();

  for(fd = start; fd < (int)curproc->fdsoft; fd++){
    if(fd >= curproc->fdcap && fdensure(curproc, fd) < 0)
      return -P9_ENOMEM;
    if(curproc->ofile[fd] == 0){
      curproc->closeexec[fd / 32] &= ~(1U << (fd % 32));
      curproc->ofile[fd] = f;
      return fd;
    }
  }
  return -P9_EMFILE;
}

static int
fdalloc(struct file *f)
{
  return fdallocfrom(f, 0);
}

int
sys_dup(void)
{
  struct file *f;
  int fd;

  if(argfd(0, 0, &f) < 0)
    return -P9_EBADF;
  if((fd=fdalloc(f)) < 0)
    return fd;
  filedup(f);
  return fd;
}

static int
isconsole(struct file *f)
{
  int yes;

  if(f->type != FD_INODE)
    return 0;
  ilock(f->ip);
  yes = f->ip->type == T_DEV && f->ip->major == CONSOLE;
  iunlock(f->ip);
  return yes;
}

int
sys_ttyctl(void)
{
  struct file *f;
  int request;

  if(argfd(0, 0, &f) < 0 || argint(1, &request) < 0)
    return -1;
  if(f->type == FD_PTY)
    return ptymode(f, request);
  if(!isconsole(f))
    return -1;
  if(request == TTY_ISATTY)
    return 0;
  if(!f->readable)
    return -1;
  return consolemode(request);
}

int
sys_ioctl(void)
{
  struct file *f;
  char *data;
  int request, size, framebuffer;

  if(argfd(0, 0, &f) < 0 || argint(1, &request) < 0)
    return -1;
  if(request == FIONREAD){
    if(f->type != FD_PIPE && f->type != FD_LOCAL)
      return -P9_ENOTTY;
    if(argptrwrite(2, &data, sizeof(int)) < 0)
      return -P9_EFAULT;
    int count = f->type == FD_PIPE ? pipequeued(f->pipe) : localqueued(f->local);
    if(count < 0)
      return count;
    *(int*)data = count;
    return 0;
  }
  if(request == NETIOINFO){
    if(f->type != FD_INODE || myproc()->uid != 0 ||
       argptrwrite(2, &data, sizeof(struct netinfo)) < 0)
      return -P9_EACCES;
    ilock(f->ip);
    int net = f->ip->type == T_DEV && f->ip->major == DEV_NET;
    int minor=f->ip->minor;
    iunlock(f->ip);
    return net ? netminorinfo(minor,(struct netinfo*)data) : -P9_ENOTTY;
  }
  if(request == KBDIOGETMODE){
    if(f->type != FD_INODE || argptrwrite(2, &data, sizeof(int)) < 0)
      return -1;
    ilock(f->ip);
    framebuffer = f->ip->type == T_DEV && f->ip->major == DEV_KEYBOARD;
    iunlock(f->ip);
    if(!framebuffer)
      return -1;
    *(int*)data = KBD_MODE_SET1;
    return 0;
  }
  if(request == FBIOGETSCANOUT){
    struct fbscanout info;
    if(f->type != FD_INODE || !f->readable)
      return -P9_ENOTTY;
    if(argptrwrite(2, &data, sizeof(info)) < 0)
      return -P9_EFAULT;
    ilock(f->ip);
    framebuffer = f->ip->type == T_DEV && f->ip->major == DEV_FB && f->ip->minor == 0;
    iunlock(f->ip);
    if(!framebuffer || gm45getscanout(&info) < 0)
      return -P9_ENOTTY;
    return copyout(myproc()->pgdir, (uint)(uptr)data, &info, sizeof(info)) < 0 ? -P9_EFAULT : 0;
  }
  if(request == FBIOGETPANEL || request == FBIOGETEDID || request == FBIOSETBRIGHTNESS){
    struct proc *p = myproc();
    union {
      struct fbpanel panel;
      struct fbedid edid;
      uint percent;
    } info;
    int rc;

    if(f->type != FD_INODE || !f->readable)
      return -P9_ENOTTY;
    ilock(f->ip);
    framebuffer = f->ip->type == T_DEV && f->ip->major == DEV_FB && f->ip->minor == 0;
    iunlock(f->ip);
    if(!framebuffer)
      return -P9_ENOTTY;
    if(request == FBIOSETBRIGHTNESS){
      if(p->uid || p->pledged || p->unveiled || !f->writable)
        return -P9_EACCES;
      if(argptr(2, &data, sizeof(info.percent)) < 0 ||
         copyin(p->pgdir, &info.percent, (uint)(uptr)data, sizeof(info.percent)) < 0)
        return -P9_EFAULT;
      return gm45brightness(info.percent);
    }
    size = request == FBIOGETPANEL ? sizeof(info.panel) : sizeof(info.edid);
    if(argptrwrite(2, &data, size) < 0)
      return -P9_EFAULT;
    rc = request == FBIOGETPANEL ? gm45getpanel(&info.panel) : gm45getedid(&info.edid);
    if(rc < 0)
      return rc;
    return copyout(p->pgdir, (uint)(uptr)data, &info, size) < 0 ? -P9_EFAULT : 0;
  }
  if(request == FBIOGETINFO || request == FBIOGETMODE){
    if(f->type != FD_INODE || !f->readable ||
       argptrwrite(2, &data, request == FBIOGETINFO ? sizeof(struct fbinfo) : sizeof(struct fbmode)) < 0)
      return -1;
    ilock(f->ip);
    framebuffer = f->ip->type == T_DEV && f->ip->major == DEV_FB && f->ip->minor == 0;
    iunlock(f->ip);
    if(!framebuffer) return -1;
    return request == FBIOGETINFO ? fbgetinfo((struct fbinfo*)data) : fbgetmode((struct fbmode*)data);
  }
  if(f->type == FD_PTY && request == TIOCSCTTY)
    return ptyioctl(f, request, 0);
  if(f->type == FD_PTY && request == TIOCGPTY){
    if(argptrwrite(2, &data, sizeof(int)) < 0)
      return -P9_EFAULT;
    return ptyioctl(f, request, data);
  }
  if(f->type != FD_PTY && !isconsole(f))
    return -1;
  if(request == TIOCGPGRP || request == TIOCSPGRP){
    if((request == TIOCGPGRP ? argptrwrite(2, &data, sizeof(int)) : argptr(2, &data, sizeof(int))) < 0)
      return -P9_EFAULT;
    int group = request == TIOCSPGRP ? *(int*)data : 0;
    int rc = ttygroup(f, request == TIOCSPGRP, &group);
    if(rc == 0 && request == TIOCGPGRP) *(int*)data = group;
    return rc;
  }
  switch(request){
  case TIOCGETA: case TIOCSETA: case TIOCSETAW: case TIOCSETAF:
    size = sizeof(struct termios);
    break;
  case TIOCGWINSZ: case TIOCSWINSZ:
    size = sizeof(struct winsize);
    break;
  default:
    return -1;
  }
  if((request == TIOCGETA || request == TIOCGWINSZ ?
      argptrwrite(2, &data, size) : argptr(2, &data, size)) < 0)
    return -1;
  return f->type == FD_PTY ? ptyioctl(f, request, data) : consoleioctl(request, data);
}

int
sys_read(void)
{
  struct file *f;
  int n;
  char *p;

  if(argfd(0, 0, &f) < 0 || argint(2, &n) < 0 || argptrwrite(1, &p, n) < 0)
    return -1;
  return fileread(f, p, n);
}

int
sys_write(void)
{
  struct file *f;
  int n;
  char *p;

  if(argfd(0, 0, &f) < 0 || argint(2, &n) < 0 || argptr(1, &p, n) < 0)
    return -1;
  return filewrite(f, p, n);
}

// positioned io does not change the shared open file offset
static int
positioned_io(int writing)
{
  struct file *f;
  int n, off, r, done=0;
  char *p;
  if(argfd(0, 0, &f)<0 || (writing?!f->writable:!f->readable))
    return -P9_EBADF;
  if(argint(2,&n)<0 || argint(3,&off)<0 || n<0 || off<0)
    return -P9_EINVAL;
  if(writing && n>0x7fffffff-off)return -P9_EOVERFLOW;
  if(f->type!=FD_INODE)return -P9_ESPIPE;
  if(n && (writing?argptr(1,&p,n):argptrwrite(1,&p,n))<0)
    return -P9_EFAULT;
  ilock(f->ip);
  if(f->ip->type!=T_FILE){iunlock(f->ip);return -P9_ESPIPE;}
  if(!n){iunlock(f->ip);return 0;}
  if(!writing){
    r=readi(f->ip,p,off,n);
    iunlock(f->ip);
    return r<0?-P9_EIO:r;
  }
  iunlock(f->ip);
  int max=f->ip->dev==INSTALLDEV?65536:8192;
#ifdef P9_LEGACY_ROOT
  if(f->ip->dev==ROOTDEV)max=1536;
#endif
  while(done<n){
    int chunk=n-done;
    if(chunk>max)chunk=max;
    begin_op();
    ilock(f->ip);
    r=writei(f->ip,p+done,off+done,chunk);
    iunlock(f->ip);
    end_op();
    if(r>0)done+=r;
    if(r!=chunk)break;
  }
  return done?done:-P9_EIO;
}
int sys_pread(void){return positioned_io(0);}
int sys_pwrite(void){return positioned_io(1);}

int
sys_close(void)
{
  int fd;
  struct file *f;

  if(argfd(0, &fd, &f) < 0)
    return -1;
  myproc()->ofile[fd] = 0;
  fileclose(f);
  return 0;
}

int
sys_fstat(void)
{
  struct file *f;
  struct stat *st;

  if(argfd(0, 0, &f) < 0 || argptrwrite(1, (void*)&st, sizeof(*st)) < 0)
    return -1;
  return filestat(f, st);
}

// give the inode another name in the filesystem
int
sys_link(void)
{
  char name[P9_NAME_BUFSIZE], *new, *old;
  struct inode *dp, *ip;

  if(argstr(0, &old) < 0 || argstr(1, &new) < 0 || trailing_slash(new))
    return -1;

  begin_op();
  namelock();
  if((ip = nameinofollow(old)) == 0)
    goto fail;

  ilock(ip);
  if(!maywrite(ip) || ip->nlink == 0x7fff || ip->type == T_DIR || (ip->flags & I_SHADOW) ||
     (myproc()->uid != 0 && myproc()->uid != ip->uid)){
    iunlockput(ip);
    goto fail;
  }

  ip->nlink++;
  if(iupdate(ip) < 0){
    ip->nlink--;
    iunlockput(ip);
    goto fail;
  }
  iunlock(ip);

  if((dp = nameiparent(new, name)) == 0)
    goto bad;
  ilock(dp);
  if(!inodeaccess(dp, M_WRITE | M_EXEC) || !maywrite(dp) ||
     dp->dev != ip->dev || dirlink(dp, name, ip->inum) < 0){
    iunlockput(dp);
    goto bad;
  }
  iunlockput(dp);
  iput(ip);

  nameunlock();
  end_op();

  return 0;

bad:
  ilock(ip);
  ip->nlink--;
  iupdate(ip);
  iunlockput(ip);
fail:
  nameunlock();
  end_op();
  return -1;
}

// ignore the dot entries when checking whether a directory is empty
static int
isdirempty(struct inode *dp)
{
  uint off = 0;
  struct p9_direntx de;
  int result;

  while((result = nextdent(dp, &off, &de)) > 0)
    if(namecmp(de.name, ".") && namecmp(de.name, ".."))
      return 0;
  return result == 0;
}

//PAGEBREAK!
static int
remove_locked(char *path, int dironly)
{
  struct inode *ip, *dp;
  char name[P9_NAME_BUFSIZE];
  uint off;

  if((dp = nameiparent(path, name)) == 0)
    return -1;

  ilock(dp);

  if(!inodeaccess(dp, M_WRITE | M_EXEC) || !maywrite(dp))
    goto bad;

  // Cannot unlink "." or "..".
  if(namecmp(name, ".") == 0 || namecmp(name, "..") == 0)
    goto bad;

  if((ip = dirlookup(dp, name, &off)) == 0)
    goto bad;
  if(ip == dp){
    iput(ip);
    goto bad;
  }
  ilock(ip);

  // in a sticky directory only root the directory owner or the file owner may remove a name
  if(ip->dev != dp->dev || !maywrite(ip) || !ip->nlink ||
     (ip->flags & I_SHADOW) || ((dironly || trailing_slash(path)) && ip->type != T_DIR) ||
     (isext2(ip) && ip->type == T_DIR && (!dironly || ip->nlink != 2)) ||
     ((dp->mode & M_STICKY) && myproc()->uid != 0 &&
      myproc()->uid != dp->uid && myproc()->uid != ip->uid)){
    iunlockput(ip);
    goto bad;
  }
  if(ip->type == T_DIR && !isdirempty(ip)){
    iunlockput(ip);
    goto bad;
  }

  if(dirreplace(dp, off, 0, 0) < 0){
    iunlockput(ip);
    goto bad;
  }
  int result = 0;
  if(ip->type == T_DIR){
    dp->nlink--;
    result = iupdate(dp);
  }
  iunlockput(dp);

  ip->nlink -= isext2(ip) && ip->type == T_DIR ? 2 : 1;
  if(iupdate(ip) < 0)
    result = -1;
  iunlockput(ip);
  return result;

bad:
  iunlockput(dp);
  return -1;
}

int
remove_path(char *path, int dironly)
{
  int result;

  namelock();
  result = remove_locked(path, dironly);
  nameunlock();
  return result;
}

static int
unlinkarg(int dironly)
{
  char *path;
  int result;

  if(argstr(0, &path) < 0)
    return -1;
  begin_op();
  result = remove_path(path, dironly);
  end_op();
  return result;
}

int
sys_unlink(void)
{
  return unlinkarg(0);
}

int
sys_unlinkdir(void)
{
  return unlinkarg(1);
}

static struct inode*
create_locked(char *path, short type, uint owner, uint group, uint mode,
              int exclusive, int *created, char *target, int *error)
{
  struct inode *ip, *dp;
  char name[P9_NAME_BUFSIZE];

  if(error) *error = -P9_ENOENT;
  if(type != T_DIR && trailing_slash(path))
    return 0;
  if((dp = nameiparent(path, name)) == 0)
    return 0;
  ilock(dp);

  int lookup = dirlookup_checked(dp, name, 0, &ip);
  if(lookup < 0){
    if(error) *error = lookup;
    iunlockput(dp);
    return 0;
  }
  if(lookup == 1){
    if(error) *error = -P9_EADDRINUSE;
    iunlockput(dp);
    ilock(ip);
    if(!exclusive && type == T_FILE && (ip->type == T_FILE || ip->type == T_DEV)){
      if(!(ip->flags & I_SYMLINK))
        return ip;
      iunlockput(ip);
      ip = namei(path);
      if(!ip)
        return 0;
      ilock(ip);
      if(ip->type == T_FILE || ip->type == T_DEV)
        return ip;
    }
    iunlockput(ip);
    return 0;
  }

  if(error) *error = -P9_EACCES;
  if(!inodeaccess(dp, M_WRITE | M_EXEC) || !maywrite(dp)){
    iunlockput(dp);
    return 0;
  }
  if(error) *error = type == T_SOCKET && !isext2(dp) ? -P9_EAFNOSUPPORT : -P9_ENOSPC;
  if((type == T_DIR && dp->nlink == 0x7fff) ||
     (type == T_SOCKET && !isext2(dp)) ||
     (ip = ialloc(dp->dev, type)) == 0){
    iunlockput(dp);
    return 0;
  }

  if(error) *error = -P9_EIO;
  ilock(ip);
  ip->mode = mode;
  ip->uid = owner;
  ip->gid = group;
  if(type == T_DEV){
    ip->major = owner;
    ip->minor = group;
    ip->uid = myproc()->uid;
    ip->gid = myproc()->gid;
  } else if(group > ID_MAX){
    ip->gid = (dp->mode & M_SETGID) ? dp->gid : myproc()->gid;
    if(type == T_DIR && (dp->mode & M_SETGID))
      ip->mode |= M_SETGID;
  }
  if(target){
    uint len = strlen(target);
    ip->flags |= I_SYMLINK;
    if(writei(ip, target, 0, len) != len)
      goto bad;
  }
  if(type == T_DIR &&
     (dirlink(ip, ".", ip->inum) < 0 || dirlink(ip, "..", dp->inum) < 0))
    goto bad;
  if(dirlink(dp, name, ip->inum) < 0)
    goto bad;
  if(type == T_DIR){
    dp->nlink++;
    if(iupdate(dp) < 0)
      goto bad;
  }
  ip->nlink = isext2(ip) && type == T_DIR ? 2 : 1;
  if(iupdate(ip) < 0)
    goto bad;
  if(created)
    *created = 1;
  iunlockput(dp);
  return ip;

bad:
  iunlockput(ip);
  iunlockput(dp);
  return 0;
}

struct inode*
create(char *path, short type, uint owner, uint group, uint mode, int exclusive, int *created)
{
  struct inode *ip;

  namelock();
  ip = create_locked(path, type, owner, group, mode, exclusive, created, 0, 0);
  nameunlock();
  return ip;
}

int
sys_unveil(void)
{
  struct proc *p = myproc();
  struct inode *ip;
  int pathaddr, permaddr, result;
  char *path, permissions[3];
  uint mask = 0, end, limit;

  if(argint(0, &pathaddr) < 0 || argint(1, &permaddr) < 0)
    return -P9_EFAULT;
  if(!pathaddr && !permaddr){
    p->unveiled = p->unveillocked = 1;
    return 0;
  }
  if(p->unveillocked)
    return -P9_EPERM;
  if(!pathaddr || !permaddr || argstrn(0, &path, P9_PATH_MAX) < 0)
    return -P9_EFAULT;
  end = usermapend(p, (uint)permaddr);
  if((uint)permaddr >= end)
    return -P9_EFAULT;
  limit = end - (uint)permaddr;
  if(limit > sizeof permissions)
    limit = sizeof permissions;
  if(copyinstr(p->pgdir, permissions, permaddr, limit) < 0)
    return -P9_EFAULT;
  for(char *s = permissions; *s; s++){
    if(*s == 'r')
      mask |= M_READ;
    else if(*s == 'x')
      mask |= M_EXEC;
    else
      return -P9_EINVAL;
  }
  begin_op();
  ip = namei(path);
  result = -P9_ENOENT;
  if(ip){
    ilock(ip);
    result = unveiladd(p, ip, mask);
    iunlockput(ip);
  }
  end_op();
  return result;
}

int
sys_open(void)
{
  char *path;
  int fd, omode, created = 0;
  uint usb_generation = 0;
  struct file *f;
  struct inode *ip;

  if(argstr(0, &path) < 0 || argint(1, &omode) < 0 ||
     (omode & ~(3 | O_CREATE | O_TRUNC | O_APPEND | O_EXCL | O_NONBLOCK | O_CLOEXEC | O_NOFOLLOW)) ||
     (omode & 3) == 3 || ((omode & (O_TRUNC | O_APPEND)) && !(omode & 3)) ||
     ((omode & O_EXCL) && !(omode & O_CREATE)) ||
     ((omode & O_NOFOLLOW) && (omode & O_CREATE) && !(omode & O_EXCL)))
    return -1;

  struct proc *p = myproc();
  for(fd = 0; fd < (int)p->fdsoft && fd < p->fdcap && p->ofile[fd]; fd++)
    ;
  if(fd == (int)p->fdsoft)
    return -P9_EMFILE;
  if(fdensure(p, fd) < 0)
    return -P9_ENOMEM;

  begin_op();

  if(omode & O_CREATE){
    ip = create(path, T_FILE, myproc()->uid, ID_MAX + 1U,
                0666 & ~myproc()->umask, omode & O_EXCL, &created);
    if(ip == 0){
      end_op();
      return -1;
    }
  } else {
    if((ip = (omode & O_NOFOLLOW ? nameinofollow(path) : namei(path))) == 0){
      end_op();
      return p->unveiled ? -P9_EACCES : -1;
    }
    ilock(ip);
    if(((omode & O_NOFOLLOW) && (ip->flags & I_SYMLINK)) ||
       (ip->type == T_DIR && (omode & ~(O_NONBLOCK | O_CLOEXEC | O_NOFOLLOW)) != O_RDONLY)){
      iunlockput(ip);
      end_op();
      return p->unveiled ? -P9_EACCES : -1;
    }
  }

  if(!unveilperm(p, ip, M_READ) || (p->pledged && ip->type == T_DEV)){
    iunlockput(ip);
    end_op();
    return -P9_EACCES;
  }
  if(!ip->type || ip->type == T_SOCKET){
    iunlockput(ip);
    end_op();
    return -1;
  }
  if(ip->type == T_DEV && ip->major >= 0 && ip->major < NDEV &&
     devsw[ip->major].available && !devsw[ip->major].available(ip->minor)){
    iunlockput(ip);
    end_op();
    return -1;
  }
  int need = (omode & O_WRONLY) ? M_WRITE :
             (omode & O_RDWR) ? M_READ | M_WRITE : M_READ;
  if((!created && !inodeaccess(ip, need)) ||
     ((need & M_WRITE) && !(diskreadonly(ip->dev) && ip->type == T_DEV && ip->major == CONSOLE) && !maywrite(ip))){
    iunlockput(ip);
    end_op();
    return -P9_EACCES;
  }
  if(ip->type == T_DEV && ip->major == DEV_USB &&
     (p->uid || need != M_READ || !usbcapacity(ip->minor, &usb_generation))){
    iunlockput(ip);
    end_op();
    return -P9_ENODEV;
  }
  f = filealloc();
  fd = f ? fdalloc(f) : -P9_ENFILE;
  if(fd < 0){
    if(f)
      fileclose(f);
    iunlockput(ip);
    end_op();
    return fd;
  }
  if(omode & O_CLOEXEC)
    myproc()->closeexec[fd / 32] |= 1U << (fd % 32);
  if(ip->type == T_DEV && (ip->major == DEV_PTY_MASTER || ip->major == DEV_PTY_SLAVE)){
    int result = ptyopen(f, ip->minor, ip->major == DEV_PTY_MASTER,
                         !!(omode & O_NONBLOCK), !(omode & 3), (omode & 3) == O_WRONLY);
    iunlockput(ip);
    end_op();
    if(result < 0){
      myproc()->ofile[fd] = 0;
      fileclose(f);
      return result;
    }
    return fd;
  }
  if((omode & O_TRUNC) && ip->type == T_FILE){
    int truncated;
#ifdef P9_LEGACY_ROOT
    if(!isext2(ip)){
      itrunc(ip);
      truncated = 0;
    } else
#endif
      truncated = vfs_ops(ip->dev)->truncate(ip);
    if(truncated < 0){
      myproc()->ofile[fd] = 0;
      fileclose(f);
      iunlockput(ip);
      end_op();
      return -1;
    }
  }
  iunlock(ip);
  end_op();

  f->type = FD_INODE;
  f->ip = ip;
  f->off = 0;
  f->usb_generation = usb_generation;
  f->nonblock = !!(omode & O_NONBLOCK);
  f->append = (omode & O_APPEND) != 0;
  f->readable = !(omode & O_WRONLY);
  f->writable = (omode & O_WRONLY) || (omode & O_RDWR);
  return fd;
}

int
sys_mkdir(void)
{
  char *path;
  struct inode *ip;

  begin_op();
  if(argstr(0, &path) < 0 || (ip = create(path, T_DIR, myproc()->uid, ID_MAX + 1U,
                                        0777 & ~myproc()->umask, 1, 0)) == 0){
    end_op();
    return -1;
  }
  iunlockput(ip);
  end_op();
  return 0;
}

int
sys_mknod(void)
{
  if(myproc()->uid != 0)
    return -1;
  struct inode *ip;
  char *path;
  int major, minor, mode;

  if(argstr(0, &path) < 0 || argint(1, &major) < 0 || argint(2, &minor) < 0 ||
     myproc()->uid != 0 || major < 0 || major >= NDEV || minor < 0 || minor > 32767)
    return -1;
  mode = major == CONSOLE || major == DEV_MEMORY ||
         major == DEV_PTY_MASTER || major == DEV_PTY_SLAVE ? 0666 :
         major == DEV_RTC ? 0444 : 0600;
  begin_op();
  if((ip = create(path, T_DEV, major, minor, mode, 1, 0)) == 0){
    end_op();
    return -1;
  }
  iunlockput(ip);
  end_op();
  return 0;
}

int
sys_chdir(void)
{
  char *path;
  struct inode *ip;
  struct proc *curproc = myproc();
  
  begin_op();
  if(argstr(0, &path) < 0 || (ip = namei(path)) == 0){
    end_op();
    return -1;
  }
  ilock(ip);
  if(ip->type != T_DIR || !inodeaccess(ip, M_EXEC)){
    iunlockput(ip);
    end_op();
    return -1;
  }
  iunlock(ip);
  iput(curproc->cwd);
  end_op();
  curproc->cwd = ip;
  return 0;
}

static int
fetchvector(uint addr, char **items, int capacity, uint *space)
{
  int i, length;
  uint item, cost, width = USER_NATIVE(myproc()->tf) ? 8 : sizeof(uint);

  if(!addr){
    items[0] = 0;
    return 0;
  }
  if(addr >= KERNBASE)
    return -1;
  for(i = 0; i < capacity; i++){
    if(fetchaddr(addr + width*i, &item) < 0)
      return -1;
    if(!item){
      items[i] = 0;
      return 0;
    }
    if(*space < sizeof(uint) ||
       (length = fetchstrn(item, &items[i], *space-sizeof(uint))) < 0)
      return -1;
    cost = ((length + 4) & ~3U) + sizeof(uint);
    if(cost > *space)
      return -1;
    *space -= cost;
  }
  return -1;
}

static int
execargs(int environment)
{
  char *path, *argv[MAXARG+1], *envp[MAXENV+1];
  uint args, vars = 0, space = PGSIZE - 6*sizeof(uint);

  if(argstrn(0, &path, P9_PATH_MAX) < 0 || argint(1, (int*)&args) < 0 || !args ||
     (environment && argint(2, (int*)&vars) < 0) ||
     fetchvector(args, argv, NELEM(argv), &space) < 0 ||
     fetchvector(vars, envp, NELEM(envp), &space) < 0)
    return -1;
  return execve(path, argv, envp);
}

int
sys_exec(void)
{
  return execargs(0);
}

int
sys_execve(void)
{
  return execargs(1);
}

int
sys_doas(void)
{
  struct doas_request {
    char path[P9_PATH_MAX], password[ACCOUNT_PASSWORD];
    char *argv[MAXARG+1];
  } *r;
  struct proc *p = myproc();
  uint args, address, used = sizeof(*r);
  int n, result = -P9_EACCES;
  char *text, *page;

  if(!creduniform(p))
    return -P9_EPERM;
  if(!p->ofile[0] || !p->ofile[1] || !p->ofile[2] || (p->closeexec[0] & 7))
    return -P9_EBADF;
  if(p->uid && !ttyforeground()) return -P9_ENOTTY;
  if(argint(1, (int*)&args) < 0 || !args || args >= KERNBASE - (MAXARG+1)*sizeof(uint))
    return -P9_EINVAL;
  if(!(page = kalloc())) return -P9_ENOMEM;
  r = (struct doas_request*)page;
  memset(page, 0, PGSIZE);
  if((n = argstrn(0, &text, sizeof(r->path))) <= 0) goto done;
  memmove(r->path, text, n);
  if((n = argstrn(2, &text, sizeof(r->password))) < 0) goto done;
  memmove(r->password, text, n);
  r->argv[0] = r->path;
  for(int i = 1; i <= MAXARG; i++){
    if(fetchaddr(args+i*sizeof(uint), &address) < 0) goto done;
    if(!address) break;
    if(i == MAXARG || used >= PGSIZE ||
       (n = fetchstrn(address, &text, PGSIZE-used)) < 0) goto done;
    r->argv[i] = page+used;
    memmove(page+used, text, n);
    used += n+1;
  }
  if(doas_authorize(r->path, r->argv, r->password) < 0) goto done;
  for(volatile char *q = r->password; q < r->password+sizeof(r->password); q++) *q = 0;
  result = execroot(r->path, r->argv);
done:
  for(volatile char *q = page; q < page+PGSIZE; q++) *q = 0;
  kfree(page);
  return result;
}

int
sys_dup2(void)
{
  struct file *f, *previous;
  struct proc *p = myproc();
  int old, new;

  if(argfd(0, &old, &f) < 0 || argint(1, &new) < 0 || new < 0 || new >= NOFILE)
    return -P9_EBADF;
  if(old != new && new >= (int)p->fdsoft)
    return -P9_EBADF;
  if(old != new){
    if(fdensure(p, new) < 0)
      return -P9_ENOMEM;
    previous = p->ofile[new];
    p->ofile[new] = filedup(f);
    p->closeexec[new / 32] &= ~(1U << (new % 32));
    if(previous)
      fileclose(previous);
  }
  return new;
}

int
sys_pipe(void)
{
  int *fd;
  struct file *rf, *wf;
  int fd0, fd1;

  if(argptrwrite(0, (void*)&fd, 2*sizeof(fd[0])) < 0)
    return -1;
  if(pipealloc(&rf, &wf) < 0)
    return -1;
  fd0 = -1;
  if((fd0 = fdalloc(rf)) < 0 || (fd1 = fdalloc(wf)) < 0){
    if(fd0 >= 0)
      myproc()->ofile[fd0] = 0;
    fileclose(rf);
    fileclose(wf);
    return fd0 < 0 ? fd0 : fd1;
  }
  fd[0] = fd0;
  fd[1] = fd1;
  return 0;
}

int
sys_lseek(void)
{
  struct file *f;
  int displacement, whence;
  long long next;

  if(argfd(0, 0, &f) < 0 || argint(1, &displacement) < 0 ||
     argint(2, &whence) < 0 || f->type != FD_INODE)
    return -1;
  ilock(f->ip);
  next = displacement;
  if(whence == SEEK_CUR)
    next += f->off;
  else if(whence == SEEK_END)
    next += f->ip->size;
  if((f->ip->type != T_FILE && f->ip->type != T_DIR) || whence < SEEK_SET || whence > SEEK_END ||
     next < 0 || next > 0x7fffffff ||
     (next > f->ip->size && (!isext2(f->ip) || f->ip->type != T_FILE))){
    iunlock(f->ip);
    return -1;
  }
  f->off = next;
  iunlock(f->ip);
  return next;
}

// walk up to the root and prepend each directory name along the way
int
sys_getcwd(void)
{
  char *dst;
  int n, len, found, result = -1;
  uint off, child;
  struct inode *ip, *parent;
  struct p9_direntx de;

  if(argint(1, &n) < 0 || n < 2 || argptrwrite(0, &dst, n) < 0)
    return -1;
  begin_op();
  ip = idup(myproc()->cwd);
  dst[--n] = 0;
  while(!isroot(ip)){
    child = ip->inum;
    if(ip->inum == EXT2ROOT && ext2host(ip->dev))
      child = ext2host(ip->dev);
    ilock(ip);
    parent = ip->type == T_DIR ? dirlookup(ip, "..", 0) : 0;
    iunlockput(ip);
    ip = parent;
    if(!ip)
      goto end;
    ilock(ip);
    found = 0;
    off = 0;
    while(ip->type == T_DIR && nextdent(ip, &off, &de) > 0){
      if(de.inum == child && namecmp(de.name, ".") && namecmp(de.name, "..")){
        found = 1;
        break;
      }
    }
    iunlock(ip);
    if(!found)
      goto put;
    len = strlen(de.name);
    if(n < len + 1)
      goto put;
    n -= len;
    memmove(dst + n, de.name, len);
    dst[--n] = '/';
  }
  if(!dst[n])
    dst[--n] = '/';
  result = strlen(dst + n);
  memmove(dst, dst + n, result + 1);
put:
  iput(ip);
end:
  end_op();
  return result;
}

int
sys_getdent(void)
{
  struct file *f;
  struct p9_direntx entry;
  char *dst;
  int result = -1;

  if(argfd(0, 0, &f) < 0 || f->type != FD_INODE || !f->readable ||
     argptrwrite(1, &dst, sizeof(entry)) < 0)
    return -1;
  ilock(f->ip);
  if(f->ip->type == T_DIR)
    result = nextdent(f->ip, &f->off, &entry);
  iunlock(f->ip);
  if(result > 0)
    memmove(dst, &entry, sizeof(entry));
  return result;
}

static int
pathstatx(int nofollow, int extended)
{
  char *path, *dst;
  struct inode *ip;
  int result = myproc()->unveiled ? -P9_EACCES : -1;

  if(argstr(0, &path) < 0 || argptrwrite(1, &dst, (extended ? sizeof(struct p9_statx2_record) : sizeof(struct statx))) < 0)
    return -1;
  begin_op();
  if((ip = (nofollow ? nameinofollow(path) : namei(path))) != 0){
    ilock(ip);
    if(!unveilperm(myproc(), ip, M_READ))
      result = -P9_EACCES;
    else if(ip->type && !(ip->flags & I_SHADOW)){
      statxi(ip, (struct statx*)dst);
      if(nofollow && (ip->flags & I_SYMLINK))
        ((struct statx*)dst)->st.type = P9_T_SYMLINK;
      if(extended) ((struct p9_statx2_record*)dst)->mtime = isext2(ip) ? ip->mtime : 0;
      result = 0;
    }
    iunlockput(ip);
  }
  end_op();
  return result;
}

int sys_statx(void) { return pathstatx(0, 0); }
int sys_lstatx(void) { return pathstatx(1, 0); }

static int
fdstatx(int extended)
{
  struct file *f;
  char *dst;

  if(argfd(0, 0, &f) < 0 || argptrwrite(1, &dst, (extended ? sizeof(struct p9_statx2_record) : sizeof(struct statx))) < 0)
    return -1;
  if(f->type == FD_PTY){
    struct statx *info = (struct statx*)dst;
    memset(info, 0, extended ? sizeof(struct p9_statx2_record) : sizeof(*info));
    info->uid = ptyowner(f->pty);
    info->mode = 0600;
    return filestat(f, &info->st);
  }
  if(f->type != FD_INODE)
    return -1;
  ilock(f->ip);
  statxi(f->ip, (struct statx*)dst);
  if(extended) ((struct p9_statx2_record*)dst)->mtime = isext2(f->ip) ? f->ip->mtime : 0;
  iunlock(f->ip);
  return 0;
}

int sys_statx2(void) { return pathstatx(0, 1); }
int sys_lstatx2(void) { return pathstatx(1, 1); }
int sys_fstatx(void) { return fdstatx(0); }
int sys_fstatx2(void) { return fdstatx(1); }

// both changes use the same path and inode lock as open
static int
setmetadata(char *path, int mode, int uid, int gid)
{
  struct proc *p = myproc();
  struct inode *ip;
  int result = -1;

  begin_op();
  if((ip = namei(path)) != 0){
    ilock(ip);
    if((ip->flags & I_SHADOW) || !maywrite(ip))
      goto put;
    uint oldmode = ip->mode, olduid = ip->uid, oldgid = ip->gid;
    if(mode >= 0){
      if(p->uid != 0 && p->uid != ip->uid)
        goto put;
      if((mode & M_SETGID) &&
         (ip->type != T_DIR || (p->uid != 0 && !procgroup(p, ip->gid))))
        goto put;
      if((mode & M_STICKY) && ip->type != T_DIR)
        goto put;
      ip->mode = mode;
    } else {
      if(p->uid != 0 &&
         (p->uid != ip->uid || uid != -1 || (gid != -1 && !procgroup(p, gid))))
        goto put;
      if(uid != -1)
        ip->uid = uid;
      if(gid != -1)
        ip->gid = gid;
      if(p->uid != 0 && gid != -1)
        ip->mode &= ~M_SETGID;
    }
    result = iupdate(ip);
    if(result < 0){
      ip->mode = oldmode;
      ip->uid = olduid;
      ip->gid = oldgid;
    }
put:
    iunlockput(ip);
  }
  end_op();
  return result;
}

int
sys_chmod(void)
{
  char *path;
  int mode;

  if(argstr(0, &path) < 0 || argint(1, &mode) < 0 || (mode & ~M_VALID))
    return -1;
  return setmetadata(path, mode, -1, -1);
}

int
sys_chown(void)
{
  char *path;
  int uid, gid;

  if(argstr(0, &path) < 0 || argint(1, &uid) < 0 || argint(2, &gid) < 0 ||
     uid < -1 || uid > ID_MAX || gid < -1 || gid > ID_MAX)
    return -1;
  return setmetadata(path, -1, uid, gid);
}

int
sys_fcntl(void)
{
  struct file *f;
  int request, flags, fd;

  if(argfd(0, &fd, &f) < 0)
    return -P9_EBADF;
  if(argint(1, &request) < 0)
    return -P9_EINVAL;
  if(request == F_DUPFD || request == F_DUPFD_CLOEXEC){
    if(argint(2, &flags) < 0 || flags < 0 || flags >= (int)myproc()->fdsoft)
      return -P9_EINVAL;
    int target = fdallocfrom(f, flags);
    if(target < 0) return target;
    filedup(f);
    if(request == F_DUPFD_CLOEXEC) myproc()->closeexec[target / 32] |= 1U << (target % 32);
    return target;
  }
  if(request == F_GETFD)
    return myproc()->closeexec[fd / 32] & (1U << (fd % 32)) ? FD_CLOEXEC : 0;
  if(request == F_SETFD){
    if(argint(2, &flags) < 0 || (flags & ~FD_CLOEXEC))
      return -P9_EINVAL;
    myproc()->closeexec[fd / 32] &= ~(1U << (fd % 32));
    if(flags & FD_CLOEXEC)
      myproc()->closeexec[fd / 32] |= 1U << (fd % 32);
    return 0;
  }
  if(request == F_GETFL)
    return (f->writable ? (f->readable ? O_RDWR : O_WRONLY) : O_RDONLY) |
           (f->append ? O_APPEND : 0) | (f->nonblock ? O_NONBLOCK : 0);
  if(request != F_SETFL || argint(2, &flags) < 0 ||
     (flags & ~(O_APPEND | O_NONBLOCK | 3)))
    return -P9_EINVAL;
  f->nonblock = !!(flags & O_NONBLOCK);
  f->append = !!(flags & O_APPEND);
  return 0;
}

int
sys_mmap(void)
{
  struct proc *p = myproc();
  struct file *f;
  struct fbinfo info;
  int addr, len, prot, flags, off, fd, writable, allowed, result;
  uint bytes;

  if(argint(0, &addr) < 0 || argint(1, &len) < 0 || argint(2, &prot) < 0 ||
     argint(3, &flags) < 0 || argint(4, &fd) < 0 || argint(5, &off) < 0 ||
     addr || off < 0 || len <= 0 ||
     !(prot & PROT_READ) || (prot & ~(PROT_READ | PROT_WRITE)))
    return -P9_EINVAL;
  writable = !!(prot & PROT_WRITE);
  if(flags == (MAP_PRIVATE | MAP_ANONYMOUS)){
    if(fd != -1 || off || (uint)len > FILEMAP_LIMIT)
      return -P9_EINVAL;
    return private_map(p, 0, 0, len, 0, writable);
  }
  if(argfd(4, 0, &f) < 0)
    return -P9_EBADF;
  if(flags == MAP_PRIVATE){
    if((uint)len > FILEMAP_LIMIT || off % PGSIZE)
      return -P9_EINVAL;
    if(f->type != FD_INODE)
      return -P9_ENODEV;
    if(!f->readable)
      return -P9_EACCES;
    ilock(f->ip);
    result = -P9_EINVAL;
    if(f->ip->type == T_FILE && (uint)off < f->ip->size &&
       PGROUNDUP(len) <= PGROUNDUP(f->ip->size - (uint)off)){
      bytes = f->ip->size - (uint)off;
      if(bytes > (uint)len)
        bytes = len;
      result = private_map(p, f->ip, off, len, bytes, writable);
    }
    iunlock(f->ip);
    return result;
  }
  if(flags != MAP_SHARED || off)
    return -P9_EINVAL;
  if(f->type != FD_INODE || fbgetinfo(&info) < 0)
    return -P9_ENODEV;
  if(p->fbmaplen)
    return -P9_EBUSY;
  ilock(f->ip);
  allowed = f->ip->type == T_DEV && f->ip->major == DEV_FB && f->ip->minor == 0;
  iunlock(f->ip);
  if(!allowed)
    return -P9_ENODEV;
  if(!f->readable || (writable && !f->writable))
    return -P9_EACCES;
  if((uint)len > PGROUNDUP(info.stride * info.height))
    return -P9_EINVAL;
  if(fbmapuser(p->pgdir, len, writable) < 0){
    deallocuvm(p->pgdir, FB_USER + len, FB_USER);
    switchuvm(p);
    return -P9_ENOMEM;
  }
  p->fbmaplen = len;
  p->fbmapwrite = writable;
  if(writable)
    fbgraphics(1);
  switchuvm(p);
  return FB_USER;
}

int
sys_munmap(void)
{
  int addr, len;
  struct proc *p = myproc();

  if(argint(0, &addr) < 0 || argint(1, &len) < 0 || len <= 0)
    return -P9_EINVAL;
  if(addr != FB_USER)
    return private_unmap(p, addr, len);
  if((uint)len != p->fbmaplen)
    return -P9_EINVAL;
  fbunmapuser(p);
  return 0;
}

int
sys_access(void)
{
  char *path;
  struct inode *ip;
  int mode, result;

  if(argstr(0, &path) < 0 || argint(1, &mode) < 0 || (mode & ~7))
    return -P9_EINVAL;
  begin_op();
  ip = nameireal(path);
  result = myproc()->unveiled ? -P9_EACCES : -P9_ENOENT;
  if(ip){
    ilock(ip);
    result = !((mode & M_WRITE) && ip->type != T_DEV && diskreadonly(ip->dev)) &&
             !((mode & M_EXEC) && ip->type == T_FILE && disknoexec(ip->dev)) &&
             unveilperm(myproc(), ip, mode) && inodeaccessid(ip, mode, 1) ? 0 : -P9_EACCES;
    iunlockput(ip);
  }
  end_op();
  return result;
}

int
sys_fchmod(void)
{
  struct file *f;
  struct inode *ip;
  struct proc *p = myproc();
  int mode, result = -P9_EPERM;

  if(argfd(0, 0, &f) < 0 || f->type != FD_INODE)
    return -P9_EBADF;
  if(argint(1, &mode) < 0 || (mode & ~M_VALID))
    return -P9_EINVAL;
  ip = f->ip;
  begin_op();
  ilock(ip);
  if(!(ip->flags & I_SHADOW) && maywrite(ip) && (!p->uid || ip->uid == p->uid) &&
     (!(mode & (M_SETGID | M_STICKY)) || ip->type == T_DIR) &&
     (!(mode & M_SETGID) || !p->uid || procgroup(p, ip->gid))){
    uint previous = ip->mode;
    ip->mode = mode;
    result = iupdate(ip) < 0 ? -P9_EIO : 0;
    if(result < 0)
      ip->mode = previous;
  }
  iunlock(ip);
  end_op();
  return result;
}

int
sys_symlink(void)
{
  char *target, *path;
  struct inode *ip;

  if(argstrn(0, &target, P9_PATH_MAX) <= 0 || argstr(1, &path) < 0)
    return -P9_EINVAL;
  begin_op();
  namelock();
  ip = create_locked(path, T_FILE, myproc()->uid, ID_MAX+1U, 0777, 1, 0, target, 0);
  if(ip)
    iunlockput(ip);
  nameunlock();
  end_op();
  return ip ? 0 : -P9_EIO;
}

int
sys_readlink(void)
{
  char *path, *buf;
  int len, result = -P9_ENOENT;
  struct inode *ip;

  if(argstr(0, &path) < 0 || argint(2, &len) < 0 || len <= 0 ||
     argptrwrite(1, &buf, len) < 0)
    return -P9_EINVAL;
  begin_op();
  if((ip = nameinofollow(path)) != 0){
    ilock(ip);
    result = ip->flags & I_SYMLINK ? readi(ip, buf, 0, len) : -P9_EINVAL;
    iunlockput(ip);
  }
  end_op();
  return result;
}

static int
maymove(struct inode *dp, struct inode *ip)
{
  int uid = myproc()->uid;

  return maywrite(ip) && !(ip->flags & I_SHADOW) &&
         (!(dp->mode & M_STICKY) || !uid || uid == dp->uid || uid == ip->uid);
}

// the namespace lock keeps the parent chain stable during the walk
static int
below(struct inode *dir, struct inode *ancestor)
{
  struct inode *ip = idup(dir), *parent;
  int n, answer = 1;

  for(n = 0; n < NINODE && ip; n++){
    if(ip == ancestor)
      break;
    if(isroot(ip)){
      answer = 0;
      break;
    }
    ilock(ip);
    parent = ip->type == T_DIR ? dirlookup(ip, "..", 0) : 0;
    iunlockput(ip);
    ip = parent;
  }
  if(ip)
    iput(ip);
  return answer;
}

static int
rename_locked(char *from, char *to)
{
  struct inode *a, *b, *src = 0, *dst = 0, *first, *second;
  uint oldoff, newoff = 0, parentoff = 0;
  char old[P9_NAME_BUFSIZE], new[P9_NAME_BUFSIZE];
  int result = -P9_ENOENT, srcdir, dstlocked = 0;

  a = nameiparent(from, old);
  b = nameiparent(to, new);
  if(!a || !b)
    goto put;
  result = -P9_EINVAL;
  if(a->dev != b->dev || !namecmp(old, ".") || !namecmp(old, "..") ||
     !namecmp(new, ".") || !namecmp(new, ".."))
    goto put;

  ilock(a);
  int lookup = dirlookup_checked(a, old, &oldoff, &src);
  iunlock(a);
  if(lookup != 1){
    result = lookup < 0 ? lookup : -P9_ENOENT;
    goto put;
  }
  ilock(src);
  srcdir = src->type == T_DIR;
  iunlock(src);
  if(!srcdir && (trailing_slash(from) || trailing_slash(to)))
    goto put;
  if(src->dev != a->dev || src == a || src == b || (srcdir && a != b && below(b, src)))
    goto put;

  first = a->inum <= b->inum ? a : b;
  second = a == b ? 0 : first == a ? b : a;
  ilock(first);
  if(second)
    ilock(second);
  ilock(src);
  result = -P9_EACCES;
  if(!inodeaccess(a, M_WRITE | M_EXEC) || !inodeaccess(b, M_WRITE | M_EXEC) ||
     !maywrite(a) || !maywrite(b) || !maymove(a, src))
    goto unlock;
  if(srcdir && a != b){
    struct inode *parent = dirlookup(src, "..", &parentoff);
    if(parent != a || b->nlink == 0x7fff){
      if(parent)
        iput(parent);
      goto unlock;
    }
    iput(parent);
  }
  lookup = dirlookup_checked(b, new, &newoff, &dst);
  if(lookup < 0){
    result = lookup;
    goto unlock;
  }
  if(dst == src){
    result = 0;
    goto unlock;
  }
  if(dst){
    result = -P9_EINVAL;
    if(dst->dev != b->dev || dst == a || dst == b)
      goto unlock;
    ilock(dst);
    dstlocked = 1;
    if(!maymove(b, dst) || (dst->type == T_DIR) != srcdir ||
       (srcdir && (!isdirempty(dst) || (isext2(dst) && dst->nlink != 2))))
      goto unlock;
    if(dirreplace(b, newoff, new, src->inum) < 0){
      result = -P9_EIO;
      goto unlock;
    }
  } else if(dirlink(b, new, src->inum) < 0){
    result = -P9_ENOSPC;
    goto unlock;
  }

  if(dirreplace(a, oldoff, 0, 0) < 0){
    result = -P9_EIO;
    goto unlock;
  }
  if(srcdir && a != b){
    if(dirreplace(src, parentoff, "..", b->inum) < 0){
      result = -P9_EIO;
      goto unlock;
    }
    a->nlink--;
    b->nlink++;
    if(iupdate(a) < 0 || iupdate(b) < 0){
      result = -P9_EIO;
      goto unlock;
    }
  }
  if(dst){
    if(srcdir){
      b->nlink--;
      if(iupdate(b) < 0){
        result = -P9_EIO;
        goto unlock;
      }
    }
    dst->nlink -= isext2(dst) && srcdir ? 2 : 1;
    if(iupdate(dst) < 0){
      result = -P9_EIO;
      goto unlock;
    }
  }
  result = 0;
unlock:
  if(dstlocked)
    iunlock(dst);
  iunlock(src);
  if(second)
    iunlock(second);
  iunlock(first);
put:
  if(dst)
    iput(dst);
  if(src)
    iput(src);
  if(b)
    iput(b);
  if(a)
    iput(a);
  return result;
}

int
sys_rename(void)
{
  char *a, *b;
  int result;

  if(argstr(0, &a) < 0 || argstr(1, &b) < 0)
    return -P9_EINVAL;
  begin_op();
  namelock();
  result = rename_locked(a, b);
  nameunlock();
  end_op();
  return result;
}

static int
socketpledge(struct file *f, int num)
{
  struct proc *p = myproc();
  int family;

  if(!p->pledged)
    return 0;
  if(f->type == FD_UDP)
    family = AF_INET;
  else if(f->type == FD_LOCAL)
    family = localfamily(f->local);
  else
    return -P9_ENOTSOCK;
  return pledgenetallows(p->promises, num, family) ? 0 : -P9_EACCES;
}

static int
localfd(int arg, struct file **f)
{
  if(argfd(arg, 0, f) < 0)
    return -P9_EBADF;
  return (*f)->type == FD_LOCAL ? 0 : -P9_ENOTSOCK;
}

static int
localaddress(struct sockaddr_un *address)
{
  char *data;
  int size;
  if(argint(2, &size) < 0 || size <= sizeof(address->sun_family) ||
     size > sizeof(*address) || argptr(1, &data, size) < 0)
    return -P9_EINVAL;
  memset(address, 0, sizeof(*address));
  if(copyin(myproc()->pgdir, address, (uint)(uptr)data, size) < 0)
    return -P9_EFAULT;
  if(address->sun_family != AF_UNIX)
    return -P9_EAFNOSUPPORT;
  if(!address->sun_path[0])
    return -P9_EINVAL;
  for(int i = 0; i < size - sizeof(address->sun_family); i++)
    if(!address->sun_path[i])
      return 0;
  return -P9_EINVAL;
}


int
sys_socket(void)
{
  int domain, type, protocol;
  if(argint(0, &domain) < 0 || argint(1, &type) < 0 ||
     argint(2, &protocol) < 0)
    return -P9_EINVAL;
  if(domain != AF_UNIX && domain != AF_INET)
    return -P9_EAFNOSUPPORT;
  if(myproc()->pledged && !pledgenetallows(myproc()->promises, SYS_socket, domain))
    return -P9_EACCES;
  int kind = type & ~(SOCK_NONBLOCK | SOCK_CLOEXEC);
  if(kind == SOCK_DGRAM){
    if(domain != AF_INET || (protocol && protocol != IPPROTO_UDP)) return -P9_EINVAL;
  } else if(kind != SOCK_STREAM || (protocol && (domain != AF_INET || protocol != IPPROTO_TCP)))
    return -P9_EINVAL;
  struct file *f = filealloc();
  if(!f)
    return -P9_ENFILE;
  int fd = fdalloc(f), result = fd;
  if(fd >= 0)
    result = kind == SOCK_DGRAM ? udpalloc(f) : localalloc(f, domain);
  if(result){
    if(fd >= 0)
      myproc()->ofile[fd] = 0;
    fileclose(f);
    return result;
  }
  if(type & SOCK_CLOEXEC)
    myproc()->closeexec[fd / 32] |= 1U << (fd % 32);
  f->nonblock = !!(type & SOCK_NONBLOCK);
  return fd;
}

static int
udpaddress(int arg,int lenarg,struct sockaddr_in *a)
{
  int size;
  char *data;
  if(argint(lenarg,&size)<0 || size!=sizeof(*a) || argptr(arg,&data,size)<0)
    return -P9_EINVAL;
  if(copyin(myproc()->pgdir, a, (uint)(uptr)data, sizeof(*a)) < 0)
    return -P9_EFAULT;
  return a->sin_family==AF_INET ? 0 : -P9_EAFNOSUPPORT;
}

int
sys_bind(void)
{
  struct file *f;
  struct sockaddr_un address;
  if(argfd(0,0,&f)<0) return -P9_EBADF;
  int gate = socketpledge(f, SYS_bind);
  if(gate < 0) return gate;
  if(f->type==FD_UDP){
    struct sockaddr_in a; int r=udpaddress(1,2,&a);
    return r<0 ? r : udpbind(f->udp,__builtin_bswap32(a.sin_addr.s_addr),__builtin_bswap16(a.sin_port),myproc()->uid==0);
  }
  int result = localfd(0, &f);
  if(result < 0)
    return result;
  if(localfamily(f->local) == AF_INET){
    struct sockaddr_in a;int r=udpaddress(1,2,&a);
    if(r<0)return r;
    uint ip=__builtin_bswap32(a.sin_addr.s_addr),port=__builtin_bswap16(a.sin_port);
    if(!port)return -P9_EINVAL;
    if(port<1024 && myproc()->uid)return -P9_EACCES;
    return ip==INADDR_LOOPBACK ? localport(f->local,port) : localbindremote(f->local,ip,port);
  }
  if((result = localaddress(&address)) < 0 || (result = localreserve(f->local)) < 0)
    return result;
  begin_op();
  struct proc *p = myproc();
  namelock();
  struct inode *ip = create_locked(address.sun_path, T_SOCKET, p->uid, ID_MAX + 1U,
                                  0777 & ~p->umask, 1, 0, 0, &result);
  nameunlock();
  if(ip)
    iunlock(ip);
  end_op();
  localname(f->local, ip);
  return ip ? 0 : result;
}

int
sys_listen(void)
{
  struct file *f;
  int backlog, result = localfd(0, &f);
  if(result < 0)
    return result;
  if((result = socketpledge(f, SYS_listen)) < 0)
    return result;
  if(argint(1, &backlog) < 0 || backlog < 0)
    return -P9_EINVAL;
  return locallisten(f->local, backlog);
}

int
sys_connect(void)
{
  struct file *f;
  struct sockaddr_un address;
  if(argfd(0,0,&f)<0) return -P9_EBADF;
  int gate = socketpledge(f, SYS_connect);
  if(gate < 0) return gate;
  if(f->type==FD_UDP){
    struct sockaddr_in a; int r=udpaddress(1,2,&a);
    return r<0 ? r : udpconnect(f->udp,__builtin_bswap32(a.sin_addr.s_addr),__builtin_bswap16(a.sin_port));
  }
  int result = localfd(0, &f);
  if(result < 0)
    return result;
  if(localfamily(f->local) == AF_INET){
    struct sockaddr_in a; int r=udpaddress(1,2,&a);
    if(r<0) return r;
    uint ip=__builtin_bswap32(a.sin_addr.s_addr),port=__builtin_bswap16(a.sin_port);
    if(!port) return -P9_EINVAL;
    return ip==INADDR_LOOPBACK ? localconnect(f->local,0,port) : localremote(f->local,ip,port,f->nonblock);
  }
  if((result = localaddress(&address)) < 0)
    return result;
  begin_op();
  struct inode *ip = namei(address.sun_path);
  if(!ip){
    end_op();
    return -P9_ENOENT;
  }
  ilock(ip);
  result = ip->type != T_SOCKET ? -P9_ECONNREFUSED :
           !inodeaccess(ip, M_WRITE) ? -P9_EACCES : 0;
  iunlock(ip);
  end_op();
  if(!result)
    result = localconnect(f->local, ip, 0);
  begin_op();
  iput(ip);
  end_op();
  return result;
}

int
sys_accept(void)
{
  struct file *listener;
  int address, result = localfd(0, &listener);
  if(result < 0)
    return result;
  if((result = socketpledge(listener, SYS_accept)) < 0)
    return result;
  if(argint(1, &address) < 0)
    return -P9_EINVAL;
  uint *len = 0;
  char *name = 0;
  uint size = 0;
  int family = localfamily(listener->local);
  struct sockaddr_in peer = { .sin_family = family, .sin_addr.s_addr = __builtin_bswap32(INADDR_LOOPBACK) };
  uint reply_size = family == AF_INET ? sizeof(peer) : sizeof(peer.sin_family);
  if(address){
    if(argptrwrite(2, (char**)&len, sizeof(*len)) < 0)
      return -P9_EFAULT;
    size = *len < reply_size ? *len : reply_size;
    if(argptrwrite(1, &name, size) < 0)
      return -P9_EFAULT;
  }
  struct file *f = filealloc();
  if(!f)
    return -P9_ENFILE;
  int fd = fdalloc(f);
  result = fd < 0 ? fd : localaccept(listener, f);
  if(result < 0){
    if(fd >= 0)
      myproc()->ofile[fd] = 0;
    fileclose(f);
    return result;
  }
  if(len){
    if(family==AF_INET){uint ip=INADDR_LOOPBACK,port=0;localpeer(f->local,&ip,&port);peer.sin_addr.s_addr=__builtin_bswap32(ip);peer.sin_port=__builtin_bswap16(port);}
    memmove(name, &peer, size);
    *len = reply_size;
  }
  return fd;
}

int
sys_openpty(void)
{
  char *fds;
  if(argptrwrite(0, &fds, 2 * sizeof(int)) < 0)
    return -P9_EFAULT;
  struct file *master = filealloc(), *slave = filealloc();
  int result = -P9_ENFILE, a = -1, b = -1;
  if(master && slave){
    a = fdalloc(master);
    if(a >= 0)
      b = fdalloc(slave);
    result = a < 0 ? a : b < 0 ? b : ptyalloc(master, slave);
  }
  if(result < 0){
    if(a >= 0)
      myproc()->ofile[a] = 0;
    if(b >= 0)
      myproc()->ofile[b] = 0;
    if(master)
      fileclose(master);
    if(slave)
      fileclose(slave);
    return result;
  }
  ((int*)fds)[0] = a;
  ((int*)fds)[1] = b;
  return result;
}

int
sys_shutdown(void)
{
  struct file *f;
  int how, result = localfd(0, &f);
  if(result < 0)
    return result;
  if((result = socketpledge(f, SYS_shutdown)) < 0)
    return result;
  if(argint(1, &how) < 0)
    return -P9_EINVAL;
  return localshutdown(f->local, how);
}

int
sys_filemtime(void)
{
  char *path, *out;
  if(argstr(0, &path) < 0 || argptrwrite(1, &out, sizeof(uint)) < 0)
    return -P9_EFAULT;
  begin_op();
  struct inode *ip = namei(path);
  int result = -P9_ENOENT;
  if(ip){
    ilock(ip);
    if(ip->type && !(ip->flags & I_SHADOW)){
      *(uint*)out = isext2(ip) ? ip->mtime : 0;
      result = 0;
    }
    iunlockput(ip);
  }
  end_op();
  return result;
}

static int
fsstat_inode(struct inode *ip, char *dst)
{
  struct p9_fsstat info;
  int result;
  ilock(ip);
  result = !ip->type ? -P9_ENOENT : !isext2(ip) ? -P9_ENOSYS :
           ext2statvfs(ip->dev, &info);
  iunlock(ip);
  if(!result)
    memmove(dst, &info, sizeof(info));
  return result;
}

int
sys_statvfs(void)
{
  char *path, *dst;
  int result = -P9_ENOENT;
  if(argstr(0, &path) < 0 || argptrwrite(1, &dst, sizeof(struct p9_fsstat)) < 0)
    return -P9_EFAULT;
  begin_op();
  struct inode *ip = namei(path);
  if(ip){
    result = fsstat_inode(ip, dst);
    iput(ip);
  }
  end_op();
  return result;
}

int
sys_fstatvfs(void)
{
  struct file *f;
  char *dst;
  if(argfd(0, 0, &f) < 0)
    return -P9_EBADF;
  if(argptrwrite(1, &dst, sizeof(struct p9_fsstat)) < 0)
    return -P9_EFAULT;
  if(f->type != FD_INODE)
    return -P9_ENODEV;
  begin_op();
  int result = fsstat_inode(f->ip, dst);
  end_op();
  return result;
}

int
sys_sendto(void)
{
  struct file *f;
  int n,flags,address;
  char *data;
  if(argfd(0,0,&f)<0) return -P9_EBADF;
  int gate = socketpledge(f, SYS_sendto);
  if(gate < 0) return gate;
  if(f->type!=FD_UDP && f->type!=FD_LOCAL) return -P9_ENOTSOCK;
  if(argint(2,&n)<0 || n<0 || argint(3,&flags)<0 || (flags&~MSG_DONTWAIT) ||
     argint(4,&address)<0 || argptr(1,&data,n)<0) return -P9_EINVAL;
  if(f->type==FD_LOCAL) return address?-P9_EISCONN:localio(f->local,data,n,f->nonblock || (flags&MSG_DONTWAIT),1);
  struct sockaddr_in a={0};
  if(address){ int r=udpaddress(4,5,&a); if(r<0) return r; }
  return udpsend(f->udp,data,n,__builtin_bswap32(a.sin_addr.s_addr),__builtin_bswap16(a.sin_port),address!=0,f->nonblock || (flags&MSG_DONTWAIT));
}

int
sys_recvfrom(void)
{
  struct file *f;
  int n,flags,address;
  char *data,*out=0;
  uint *len=0,size=0,src=0,port=0;
  if(argfd(0,0,&f)<0) return -P9_EBADF;
  int gate = socketpledge(f, SYS_recvfrom);
  if(gate < 0) return gate;
  if(f->type!=FD_UDP && f->type!=FD_LOCAL) return -P9_ENOTSOCK;
  if(argint(2,&n)<0 || n<0 || argint(3,&flags)<0 || (flags&~MSG_DONTWAIT) ||
     argint(4,&address)<0 || argptrwrite(1,&data,n)<0) return -P9_EINVAL;
  if(f->type==FD_LOCAL) return address?-P9_EINVAL:localio(f->local,data,n,f->nonblock || (flags&MSG_DONTWAIT),0);
  struct sockaddr_in a={0};
  if(address){
    if(argptrwrite(5,(char**)&len,sizeof(*len))<0) return -P9_EFAULT;
    size=*len<sizeof(a)?*len:sizeof(a);
    if(argptrwrite(4,&out,size)<0) return -P9_EFAULT;
  }
  int r=udprecv(f->udp,data,n,&src,&port,f->nonblock || (flags&MSG_DONTWAIT));
  if(r>=0 && address){
    a.sin_family=AF_INET; a.sin_addr.s_addr=__builtin_bswap32(src); a.sin_port=__builtin_bswap16(port);
    memmove(out,&a,size); *len=sizeof(a);
  }
  return r;
}

int
sys_setsockopt(void)
{
  struct file *f; int level,opt,len,v; char *data;
  if(argfd(0,0,&f)<0) return -P9_EBADF;
  int gate = socketpledge(f, SYS_setsockopt);
  if(gate < 0) return gate;
  if(f->type!=FD_UDP) return -P9_ENOPROTOOPT;
  if(argint(1,&level)<0 || argint(2,&opt)<0 || argint(4,&len)<0 || len!=sizeof(v) || argptr(3,&data,len)<0)
    return -P9_EINVAL;
  if(level!=SOL_SOCKET || opt!=SO_BROADCAST) return -P9_ENOPROTOOPT;
  if(copyin(myproc()->pgdir, &v, (uint)(uptr)data, sizeof(v)) < 0)
    return -P9_EFAULT;
  return udpbroadcast(f->udp,v);
}

static int socketaddressquery(int peer)
{
  struct file *f;uint *len;char *dst;uint addr=0,port=0;
  if(argfd(0,0,&f)<0)return -P9_EBADF;
  int gate = socketpledge(f, peer ? SYS_getpeername : SYS_getsockname);
  if(gate < 0) return gate;
  if(f->type!=FD_LOCAL || localfamily(f->local)!=AF_INET)return -P9_ENOTSOCK;
  if(argptrwrite(2,(char**)&len,sizeof(*len))<0)return -P9_EFAULT;
  struct sockaddr_in a={0};uint n=*len<sizeof(a)?*len:sizeof(a);
  if(argptrwrite(1,&dst,n)<0)return -P9_EFAULT;
  int r=localaddressquery(f->local,peer,&addr,&port);if(r<0)return r;
  a.sin_family=AF_INET;a.sin_addr.s_addr=__builtin_bswap32(addr);a.sin_port=__builtin_bswap16(port);
  memmove(dst,&a,n);*len=sizeof(a);return 0;
}
int sys_getsockname(void){return socketaddressquery(0);}
int sys_getpeername(void){return socketaddressquery(1);}
int sys_getsockopt(void)
{
  struct file *f;int level,opt;uint *len;char *dst;
  if(argfd(0,0,&f)<0)return -P9_EBADF;
  int gate = socketpledge(f, SYS_getsockopt);
  if(gate < 0) return gate;
  if(f->type!=FD_LOCAL || localfamily(f->local)!=AF_INET)return -P9_ENOTSOCK;
  if(argint(1,&level)<0 || argint(2,&opt)<0 || level!=SOL_SOCKET || opt!=SO_ERROR)return -P9_ENOPROTOOPT;
  if(argptrwrite(4,(char**)&len,sizeof(*len))<0 || *len<sizeof(int) || argptrwrite(3,&dst,sizeof(int))<0)return -P9_EINVAL;
  int e=localsoerror(f->local);memmove(dst,&e,sizeof(e));*len=sizeof(e);return 0;
}

int
sys_ip4config(void)
{
  int cmd; char *data; struct ip4config cfg;
  if(argint(0,&cmd)<0 || (cmd!=IP4_GET && cmd!=IP4_SET && cmd!=IP4_GET_EM && cmd!=IP4_GET_RE)) return -P9_EINVAL;
  if(myproc()->pledged && !pledgeallows(myproc()->promises, SYS_ip4config, cmd)) return -P9_EACCES;
  if(cmd==IP4_SET && myproc()->uid) return -P9_EACCES;
  if(cmd==IP4_GET_EM || cmd==IP4_GET_RE){
    struct netinfo info;
    if(argptrwrite(1,&data,sizeof(info))<0)return -P9_EFAULT;
    int r=netminorinfo(cmd==IP4_GET_RE,&info);
    if(!r && copyout(myproc()->pgdir,(uint)(uptr)data,&info,sizeof(info))<0)return -P9_EFAULT;
    return r;
  }
  if((cmd==IP4_GET?argptrwrite(1,&data,sizeof(cfg)):argptr(1,&data,sizeof(cfg)))<0) return -P9_EFAULT;
  if(cmd==IP4_SET && copyin(myproc()->pgdir, &cfg, (uint)(uptr)data, sizeof(cfg)) < 0)
    return -P9_EFAULT;
  int r=ip4configure(cmd,&cfg);
  if(!r && cmd==IP4_GET && copyout(myproc()->pgdir, (uint)(uptr)data, &cfg, sizeof(cfg)) < 0)
    return -P9_EFAULT;
  return r;
}

int
sys_pfctl(void)
{
  struct proc *p=myproc();
  struct pf_status status;
  int op;
  char *data;

  if(p->uid)
    return -P9_EPERM;
  if(argint(0,&op)<0 || (op!=PF_GET && op!=PF_SET))
    return -P9_EINVAL;
  if(argptrwrite(1,&data,sizeof status)<0)
    return -P9_EFAULT;
  if(op==PF_SET && copyin(p->pgdir,&status,(uint)(uptr)data,sizeof status)<0)
    return -P9_EFAULT;
  int r=pfconfigure(op,&status);
  if(!r && copyout(p->pgdir,(uint)(uptr)data,&status,sizeof status)<0)
    return -P9_EFAULT;
  return r;
}

int
sys_ip4echo(void)
{
  char *data; struct ip4echo echo;
  if(argptrwrite(0,&data,sizeof(echo))<0) return -P9_EFAULT;
  memmove(&echo,data,sizeof(echo));
  int r=ip4ping(&echo);
  if(!r) memmove(data,&echo,sizeof(echo));
  return r;
}

int
sys_ip4trace(void)
{
  char *data;struct ip4trace t;
  if(argptrwrite(0,&data,sizeof t)<0)return -P9_EFAULT;
  memmove(&t,data,sizeof t);int r=ip4trace(&t);
  if(!r)memmove(data,&t,sizeof t);
  return r;
}

int
sys_filelock(void)
{
  struct file *f;
  int op;
  if(argfd(0, 0, &f) < 0 || argint(1, &op) < 0)
    return -P9_EINVAL;
  return filelock(f, op);
}

int
sys_filetruncate(void)
{
  struct file *f;
  int length, result = -P9_EINVAL;
  if(argfd(0, 0, &f) < 0 || argint(1, &length) < 0 || length != 0 ||
     f->type != FD_INODE || !f->writable)
    return -P9_EINVAL;
  begin_op();
  ilock(f->ip);
  if(f->ip->type == T_FILE){
#ifdef P9_LEGACY_ROOT
    if(!isext2(f->ip)){
      itrunc(f->ip);
      result = 0;
    } else
#endif
      result = vfs_ops(f->ip->dev)->truncate(f->ip);
  }
  iunlock(f->ip);
  end_op();
  return result;
}
