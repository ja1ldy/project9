/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "../kernel/core.c"
extern int puts(const char *);
extern void abort(void) __attribute__((noreturn));
#define CHECK(x) do { if(!(x)){puts("core register test failed at " #x);abort();} } while(0)

static struct proc proc;
static struct inode inode;
static int failwrite, writes, creates, drops, depth;
static char captured[sizeof(struct core_header) + 512];

struct proc *myproc(void) { return &proc; }
void begin_op(void) { depth++; }
void end_op(void) { depth--; }
void iunlock(struct inode *ip) { CHECK(ip == &inode); }
void iput(struct inode *ip) { CHECK(ip == &inode && depth == 1); drops++; }
int creduniform(struct proc *p) { return p->uid == p->ruid && p->uid == p->suid &&
                                       p->gid == p->rgid && p->gid == p->sgid; }
struct inode *create(char *path, short type, uint uid, uint gid, uint mode, int exclusive, int *made)
{
  (void)made;
  CHECK(depth == 1 && !strncmp(path, "core.42", 8) && type == T_FILE &&
        uid == proc.uid && gid == proc.gid && mode == 0600 && exclusive);
  creates++;
  return &inode;
}
int filewrite(struct file *out, char *data, int n)
{
  CHECK(out->ip == &inode && out->writable && out->type == FD_INODE);
  writes++;
  if(failwrite == writes)
    return n - 1;
  int off = writes == 1 ? 0 : sizeof(struct core_header);
  CHECK(off + n <= sizeof(captured));
  memmove(captured + off, data, n);
  return n;
}
char *uva2ka(pde_t *pgdir, char *va) { (void)pgdir; (void)va; return 0; }
void cprintf(char *fmt, ...) { (void)fmt; }

int
main(void)
{
  struct trapframe src, dst, expected;

  memset(&src, 0xa5, sizeof(src));
  src.eax = 123;
  src.eip = 0x1000;
  src.esp = 0x2000;
  src.oesp = 0xfc001000;
  expected = src;
  expected.oesp = 0;
  expected.padding1 = expected.padding2 = expected.padding3 = expected.padding4 = 0;
  expected.padding5 = expected.padding6 = 0;
  core_registers(&dst, &src);
  CHECK(!memcmp(&dst, &expected, sizeof(dst)));
  CHECK(src.oesp == 0xfc001000 && src.padding1 == 0xa5a5);
  puts("core register export clears kernel stack address and segment padding");
  proc.pid = 42;
  failwrite = 1;
  CHECK(!coredump(&src) && creates == 1 && drops == 1 && !depth);
  writes = failwrite = 0;
  proc.sz = 512;
  memset(captured, 0xa5, sizeof(captured));
  CHECK(coredump(&src) && writes == 2 && creates == 2 && drops == 2 && !depth);
  struct core_header header;
  memmove(&header, captured, sizeof(header));
  CHECK(header.saved_size == 512 && !header.registers.oesp);
  for(uint i = sizeof(header); i < sizeof(captured); i++)
    CHECK(!captured[i]);
  writes = 0;
  failwrite = 2;
  CHECK(!coredump(&src) && writes == 2 && creates == 3 && drops == 3 && !depth);
  proc.credchanged = 1;
  CHECK(!coredump(&src) && creates == 3);
  puts("core header short write zero fill partial data and credential denial tests passed");
  return 0;
}
