/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "../fs/pipe.c"

extern int puts(const char *);
extern void abort(void) __attribute__((noreturn));
#define CHECK(x) do { if(!(x)){ puts("pipe interrupt failed at " #x); abort(); } } while(0)

static struct proc current;
static struct pipe pipe;
static char data[PIPESIZE * 2];
static int waits;

struct proc *myproc(void) { return &current; }
void acquire(struct spinlock *lock) { CHECK(lock == &pipe.lock && !lock->locked); lock->locked = 1; }
void release(struct spinlock *lock) { CHECK(lock == &pipe.lock && lock->locked); lock->locked = 0; }
void wakeup(void *chan) { CHECK(chan == &pipe.nread || chan == &pipe.nwrite); }
void selectnotify(void) {}
int sleepintr(void *chan, struct spinlock *lock)
{
  CHECK((chan == &pipe.nread || chan == &pipe.nwrite) && lock == &pipe.lock && lock->locked);
  waits++;
  return -1;
}

int
main(void)
{
  pipe.capacity = PIPESIZE;
  pipe.readopen = pipe.writeopen = 1;
  CHECK(piperead(&pipe, data, 1, 0) == -P9_EINTR && waits == 1 && !pipe.lock.locked);
  CHECK(piperead(&pipe, data, 1, 1) == -P9_EAGAIN && waits == 1);
  current.killed = 1;
  CHECK(piperead(&pipe, data, 1, 0) == -P9_EINTR && waits == 1);
  current.killed = 0;
  memset(data, 'x', sizeof(data));
  CHECK(pipewrite(&pipe, data, sizeof(data), 0) == PIPESIZE && waits == 2);
  CHECK(pipe.nwrite == PIPESIZE && !pipe.nread && !pipe.lock.locked);
  CHECK(pipewrite(&pipe, data, 1, 0) == -P9_EINTR && waits == 3);
  CHECK(pipe.nwrite == PIPESIZE && !pipe.lock.locked);
  CHECK(pipewrite(&pipe, data, 1, 1) == -P9_EAGAIN && waits == 3);
  memset(data, 0, sizeof(data));
  CHECK(piperead(&pipe, data, sizeof(data), 0) == PIPESIZE && waits == 3);
  for(int i = 0; i < PIPESIZE; i++)
    CHECK(data[i] == 'x');
  CHECK(pipe.nread == pipe.nwrite && !pipe.lock.locked);
  pipe.writeopen = 0;
  CHECK(piperead(&pipe, data, 1, 0) == 0 && waits == 3);
  pipe.readopen = 0;
  CHECK(pipewrite(&pipe, data, 1, 0) == -P9_EPIPE && waits == 3);
  puts("pipe EINTR nonblocking EOF and partial write accounting tests passed");
  return 0;
}
