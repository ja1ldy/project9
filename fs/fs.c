/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "types.h"
#include "defs.h"
#include "param.h"
#include "stat.h"
#include "mode.h"
#include "devices.h"
#include "mmu.h"
#include "proc.h"
#include "spinlock.h"
#include "sleeplock.h"
#include "fs.h"
#include "kassert.h"
#include "file.h"
#include "ext2.h"
#include "vfs.h"
#include "p9records.h"
#include "p9abi.h"

// inodes
//
// an inode describes a single unnamed file
// The inode disk structure holds metadata: the file's type,
// its size the number of links referring to it and the
// list of blocks holding the file's content.
//
// the inode cache gives processes a shared place to lock an inode
// keep the reference from iget while you still need the inode
// use ilock to load its metadata and protect it while you work
// drop the sleep lock with iunlock and release the reference with iput
//
// the cache spin lock protects the device inode number and reference count
// the inode sleep lock protects its remaining fields and contents

#include "icache.inc"

static struct sleeplock namespace;

void
iinit(void)
{
  icacheinit();
  initsleeplock(&namespace, "namespace");
}

//PAGEBREAK!
// set the on disk type and return an unlocked reference to the new inode
struct inode*
ialloc(uint dev, short type)
{
  struct inode *reserved = icache_reserve(dev);
  if(!reserved)
    return 0;
  return icache_finish(reserved, vfs_ops(dev)->alloc(dev, type));
}

int
iupdate(struct inode *ip)
{
  return vfs_ops(ip->dev)->save(ip);
}

// lock the given inode
// reads the inode from disk if necessary
void
ilock(struct inode *ip)
{
  if(ip == 0 || ip->ref < 1)
    panic("ilock");

  acquiresleep(&ip->lock);

  if(!ip->valid){
    ip->type = 0;
    ip->nlink = 1;
    ip->flags = 0;
    vfs_ops(ip->dev)->load(ip);
    ip->valid = 1;
  }
}

// unlock the given inode
void
iunlock(struct inode *ip)
{
  if(ip == 0 || !holdingsleep(&ip->lock) || ip->ref < 1)
    panic("iunlock");

  releasesleep(&ip->lock);
}

// drop a reference to an in memory inode
// if that was the last reference the inode cache entry can
// be recycled
// if that was the last reference and the inode has no links
// to it, free the inode (and its content) on disk.
// All calls to iput() must be inside a transaction in
// case it has to free the inode
void
iput(struct inode *ip)
{
  acquire(&icache.lock);
  KASSERT(ip->ref > 0);
  if(ip->ref == 1 && ip->valid && ip->nlink == 0){
    // the only reference is ours so taking the inode lock cannot sleep
    acquiresleep(&ip->lock);
    ip->retiring = 1;
    release(&icache.lock);
    acquiresleep(&icache.lifetime);

    vfs_ops(ip->dev)->drop(ip);
    ip->type = 0;
    ip->valid = 0;

    releasesleep(&ip->lock);
    acquire(&icache.lock);
    icache_release(ip);
    release(&icache.lock);
    releasesleep(&icache.lifetime);
    return;
  }
  icache_release(ip);
  release(&icache.lock);
}

// common idiom unlock then put
void
iunlockput(struct inode *ip)
{
  iunlock(ip);
  iput(ip);
}

// copy stat information from inode
// caller must hold ip to lock
void
stati(struct inode *ip, struct stat *st)
{
  st->dev = ip->dev;
  st->ino = ip->inum;
  st->type = ip->type;
  st->nlink = ip->nlink;
  st->size = ip->size;
}

//PAGEBREAK!
// read data from inode
// caller must hold ip to lock
int
readi(struct inode *ip, char *dst, uint off, uint n)
{
  if(ip->type != T_DEV)
    return vfs_ops(ip->dev)->read(ip, dst, off, n);
  if(ip->major < 0 || ip->major >= NDEV || !devsw[ip->major].read)
    return -1;
  return devsw[ip->major].read(ip, dst, n, off, 0);
}

int
writei(struct inode *ip, char *src, uint off, uint n)
{
  if(ip->type != T_DEV)
    return vfs_ops(ip->dev)->write(ip, src, off, n);
  if(ip->major < 0 || ip->major >= NDEV || !devsw[ip->major].write)
    return -1;
  return devsw[ip->major].write(ip, src, n, 0);
}

//PAGEBREAK!
// directories

int
namecmp(const char *s, const char *t)
{
  return strncmp(s, t, P9_NAME_BUFSIZE);
}

// look for a directory entry in a directory
// If found, set *poff to byte offset of entry.
int
dirlookup_checked(struct inode *dp, char *name, uint *poff, struct inode **out)
{
  uint inum, dev = dp->dev;
  int result;

  *out = 0;
  if(dp->type != T_DIR)
    return -P9_ENOTDIR;
  if(strlen(name) > P9_NAME_MAX)
    return -P9_EINVAL;
  if(ext2host(dev) && dp->inum == EXT2ROOT && !namecmp(name, "..")){
    dev = ROOTDEV;
    inum = ROOTINO;
  } else {
    result = vfs_ops(dev)->lookup(dp, name, &inum, poff);
    if(result != 1)
      return result < 0 ? -P9_EIO : 0;
    if(isroot(dp)){
      if(inum == ext2host(EXT2DEV)){
        dev = EXT2DEV;
        inum = EXT2ROOT;
      } else if(inum == ext2host(INSTALLDEV)){
        dev = INSTALLDEV;
        inum = EXT2ROOT;
      }
    }
  }
  *out = iget(dev, inum);
  return *out ? 1 : -P9_ENOMEM;
}

struct inode*
dirlookup(struct inode *dp, char *name, uint *poff)
{
  struct inode *ip;

  return dirlookup_checked(dp, name, poff, &ip) == 1 ? ip : 0;
}

int
dirlink(struct inode *dp, char *name, uint inum)
{
  struct inode *ip;

  if(dirlookup_checked(dp, name, 0, &ip) != 0){
    if(ip)
      iput(ip);
    return -1;
  }
  return vfs_ops(dp->dev)->insert(dp, name, inum);
}

int
nextdent(struct inode *dp, uint *off, struct p9_direntx *out)
{
  memset(out, 0, sizeof(*out));
  return vfs_ops(dp->dev)->next(dp, off, out);
}

int
dirreplace(struct inode *dp, uint off, const char *name, uint inum)
{
  return vfs_ops(dp->dev)->replace(dp, off, name, inum);
}

int
isroot(struct inode *ip)
{
  return ip->dev == ROOTDEV && ip->inum == ROOTINO;
}

#include "namei.inc"

void namelock(void) { acquiresleep(&namespace); }
void nameunlock(void) { releasesleep(&namespace); }

void
statxi(struct inode *ip, struct statx *st)
{
  memset(st, 0, sizeof(*st));
  stati(ip, &st->st);
  st->uid = ip->uid;
  st->gid = ip->gid;
  st->mode = ip->mode;
}

// hold the inode lock while checking the callers access
int
inodeaccessid(struct inode *ip, int need, int real)
{
  struct proc *p = myproc();
  int uid = real ? p->ruid : p->uid;
  uint bits = ip->mode;

  if(!ip->type || (ip->flags & I_SHADOW))
    return 0;
  if(uid == 0)
    return ip->type != T_FILE || !(need & M_EXEC) || (bits & 0111);
  if(uid == ip->uid ||
     (p->console_session && !ip->uid && ip->type == T_DEV &&
      console_raw_device(ip->major, ip->minor)))
    bits >>= 6;
  else if(procgroupid(p, ip->gid, real))
    bits >>= 3;
  return (bits & need) == need;
}

int
inodeaccess(struct inode *ip, int need)
{
  return inodeaccessid(ip, need, 0);
}
