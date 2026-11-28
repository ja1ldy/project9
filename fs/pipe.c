/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "types.h"
#include "defs.h"
#include "param.h"
#include "mmu.h"
#include "proc.h"
#include "fs.h"
#include "spinlock.h"
#include "sleeplock.h"
#include "file.h"
#include "p9abi.h"

#define PIPESIZE 2048
#define SOCKET_PAGES 8

struct pipe {
  struct spinlock lock;
  char data[PIPESIZE];
  char *pages[SOCKET_PAGES];
  uint capacity;
  uint nread;     // number of bytes read
  uint nwrite;    // number of bytes written
  int readopen;   // read fd is still open
  int writeopen;  // write fd is still open
};

_Static_assert(sizeof(struct pipe) <= PGSIZE, "pipe must fit in one page");

int
pipequeued(struct pipe *p)
{
  acquire(&p->lock);
  int count = p->nwrite - p->nread;
  release(&p->lock);
  return count;
}

static int
pipeallocx(struct file **f0, struct file **f1, int socket)
{
  struct pipe *p;

  p = 0;
  *f0 = *f1 = 0;
  if((*f0 = filealloc()) == 0 || (*f1 = filealloc()) == 0)
    goto bad;
  if((p = (struct pipe*)kalloc()) == 0)
    goto bad;
  memset(p, 0, sizeof(*p));
  p->capacity = socket ? SOCKET_PAGES * PGSIZE : PIPESIZE;
  if(socket){
    for(int i = 0; i < SOCKET_PAGES; i++)
      if((p->pages[i] = kalloc()) == 0)
        goto bad;
  }
  p->readopen = 1;
  p->writeopen = 1;
  p->nwrite = 0;
  p->nread = 0;
  initlock(&p->lock, "pipe");
  (*f0)->type = FD_PIPE;
  (*f0)->readable = 1;
  (*f0)->writable = 0;
  (*f0)->pipe = p;
  (*f1)->type = FD_PIPE;
  (*f1)->readable = 0;
  (*f1)->writable = 1;
  (*f1)->pipe = p;
  return 0;

//PAGEBREAK: 20
 bad:
  if(p){
    for(int i = 0; i < SOCKET_PAGES; i++)
      if(p->pages[i]) kfree(p->pages[i]);
    kfree((char*)p);
  }
  if(*f0)
    fileclose(*f0);
  if(*f1)
    fileclose(*f1);
  return -1;
}

int
pipealloc(struct file **f0, struct file **f1)
{
  return pipeallocx(f0, f1, 0);
}

int
socketpipealloc(struct file **f0, struct file **f1)
{
  return pipeallocx(f0, f1, 1);
}

static char *
pipechunk(struct pipe *p, uint pos, uint *length)
{
  uint offset = pos & (p->capacity - 1);
  if(p->capacity == PIPESIZE){
    *length = PIPESIZE - offset;
    return p->data + offset;
  }
  *length = PGSIZE - (offset & (PGSIZE - 1));
  return p->pages[offset / PGSIZE] + (offset & (PGSIZE - 1));
}

void
pipeclose(struct pipe *p, int writable)
{
  acquire(&p->lock);
  if(writable){
    p->writeopen = 0;
    wakeup(&p->nread);
  } else {
    p->readopen = 0;
    wakeup(&p->nwrite);
  }
  selectnotify();
  if(p->readopen == 0 && p->writeopen == 0){
    release(&p->lock);
    for(int i = 0; i < SOCKET_PAGES; i++)
      if(p->pages[i]) kfree(p->pages[i]);
    kfree((char*)p);
  } else
    release(&p->lock);
}

//PAGEBREAK: 40
int
pipewrite(struct pipe *p, char *addr, int n, int nonblock)
{
  int i, error;

  acquire(&p->lock);
  for(i = 0; i < n; ){
    if(!p->readopen){
      release(&p->lock);
      return i ? i : -P9_EPIPE;
    }
    while(p->nwrite == p->nread + p->capacity){  //DOC: pipewrite-full
      if(p->readopen == 0 || myproc()->killed){
        error = p->readopen ? P9_EINTR : P9_EPIPE;
        release(&p->lock);
        return i ? i : -error;
      }
      wakeup(&p->nread);
      selectnotify();
      if(nonblock){
        release(&p->lock);
        return i ? i : -P9_EAGAIN;
      }
      if(sleepintr(&p->nwrite, &p->lock) < 0){
        release(&p->lock);
        return i ? i : -P9_EINTR;
      }
    }
    if(!p->readopen){
      release(&p->lock);
      return i ? i : -P9_EPIPE;
    }
    uint count, freebytes = p->capacity - (p->nwrite - p->nread);
    char *dst = pipechunk(p, p->nwrite, &count);
    if(count > freebytes) count = freebytes;
    if(count > (uint)(n-i)) count = n-i;
    memmove(dst, addr+i, count);
    p->nwrite += count;
    i += count;
  }
  wakeup(&p->nread);
  selectnotify();
  release(&p->lock);
  return n;
}

int
piperead(struct pipe *p, char *addr, int n, int nonblock)
{
  int i;

  if(n == 0) return 0;
  acquire(&p->lock);
  while(p->nread == p->nwrite && p->writeopen){  //DOC: pipe-empty
    if(nonblock){
      release(&p->lock);
      return -P9_EAGAIN;
    }
    if(myproc()->killed){
      release(&p->lock);
      return -1;
    }
    if(sleepintr(&p->nread, &p->lock) < 0){
      release(&p->lock);
      return -1;
    }
  }
  for(i = 0; i < n && p->nread != p->nwrite; ){
    uint count, available = p->nwrite - p->nread;
    char *src = pipechunk(p, p->nread, &count);
    if(count > available) count = available;
    if(count > (uint)(n-i)) count = n-i;
    memmove(addr+i, src, count);
    p->nread += count;
    i += count;
  }
  wakeup(&p->nwrite);
  if(i)
    selectnotify();
  release(&p->lock);
  return i;
}

int
pipeready(struct pipe *p, int writing)
{
  int ready;

  acquire(&p->lock);
  ready = writing ? !p->readopen || p->nwrite - p->nread < p->capacity :
                    !p->writeopen || p->nread != p->nwrite;
  release(&p->lock);
  return ready;
}

int
pipeevents(struct pipe *p, int writing)
{
  acquire(&p->lock);
  int flags = writing ? (p->readopen ? 0 : POLLERR) : (p->writeopen ? 0 : POLLHUP);
  release(&p->lock);
  return flags;
}
