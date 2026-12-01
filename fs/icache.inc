/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

struct inodepage {
  struct inodepage *next;
  uint used;
  struct inode entries[(PGSIZE - sizeof(void*) - sizeof(uint)) / sizeof(struct inode)];
};

_Static_assert(sizeof(struct inodepage) <= PGSIZE, "inode page exceeds a page");

static struct {
  struct spinlock lock;
  struct sleeplock lifetime;
  struct inodepage *pages;
  uint used;
} icache;

static void
icacheinit(void)
{
  initlock(&icache.lock, "icache");
  initsleeplock(&icache.lifetime, "inode lifetime");
}

static struct inode*
icache_find(uint dev, uint inum)
{
  struct inodepage *page;
  struct inode *ip;

  for(page = icache.pages; page; page = page->next)
    for(ip = page->entries; ip < page->entries + NELEM(page->entries); ip++)
      if(ip->ref && ip->dev == dev && ip->inum == inum)
        return ip;
  return 0;
}

/* reserve memory before allocating a new inode on disk */
static struct inode*
icache_alloc(uint dev, uint inum)
{
  struct inodepage *page;
  struct inode *ip;

  if(icache.used >= NINODE_ACTIVE)
    return 0;
  for(page = icache.pages; page; page = page->next)
    if(page->used < NELEM(page->entries))
      break;
  if(!page){
    page = (struct inodepage*)kalloc();
    if(!page)
      return 0;
    memset(page, 0, PGSIZE);
    page->next = icache.pages;
    icache.pages = page;
  }
  for(ip = page->entries; ip < page->entries + NELEM(page->entries); ip++){
    if(!ip->ref){
      memset(ip, 0, sizeof(*ip));
      initsleeplock(&ip->lock, "inode");
      ip->dev = dev;
      ip->inum = inum;
      ip->ref = 1;
      page->used++;
      icache.used++;
      return ip;
    }
  }
  panic("icache: count");
}

static void
icache_release(struct inode *ip)
{
  struct inodepage *page, **link;

  KASSERT(ip->ref > 0);
  if(--ip->ref)
    return;
  page = (struct inodepage*)((uptr)ip & ~((uptr)PGSIZE - 1));
  icache.used--;
  if(--page->used == 0){
    for(link = &icache.pages; *link != page; link = &(*link)->next)
      ;
    *link = page->next;
    kfree((char*)page);
  }
}

static struct inode*
icache_reserve(uint dev)
{
  struct inode *ip;

  acquiresleep(&icache.lifetime);
  acquire(&icache.lock);
  ip = icache_alloc(dev, 0);
  release(&icache.lock);
  if(!ip)
    releasesleep(&icache.lifetime);
  return ip;
}

/* serialize disk inode number reuse with removal of the old cache identity */
static struct inode*
icache_finish(struct inode *reserved, uint inum)
{
  struct inode *ip = 0;

  acquire(&icache.lock);
  if(inum){
    ip = icache_find(reserved->dev, inum);
    if(!ip){
      reserved->inum = inum;
      ip = reserved;
    } else if(!ip->retiring){
      ip->ref++;
    } else {
      ip = 0;
    }
  }
  if(ip != reserved)
    icache_release(reserved);
  release(&icache.lock);
  releasesleep(&icache.lifetime);
  return ip;
}

struct inode*
iget(uint dev, uint inum)
{
  struct inode *ip;

  if(!inum)
    return 0;
  acquire(&icache.lock);
  ip = icache_find(dev, inum);
  if(ip){
    if(ip->retiring)
      ip = 0;
    else
      ip->ref++;
  } else {
    ip = icache_alloc(dev, inum);
  }
  release(&icache.lock);
  return ip;
}

struct inode*
idup(struct inode *ip)
{
  acquire(&icache.lock);
  KASSERT(ip->ref > 0 && !ip->retiring);
  ip->ref++;
  release(&icache.lock);
  return ip;
}

int
inodebusy(uint dev)
{
  struct inodepage *page;
  struct inode *ip;
  int busy = 0;

  acquire(&icache.lock);
  for(page = icache.pages; page && !busy; page = page->next)
    for(ip = page->entries; ip < page->entries + NELEM(page->entries); ip++)
      if(ip->ref && ip->dev == dev){
        busy = 1;
        break;
      }
  release(&icache.lock);
  return busy;
}
