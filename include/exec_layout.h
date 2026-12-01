/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#ifndef P9_EXEC_LAYOUT_H
#define P9_EXEC_LAYOUT_H
#define EXEC_STACK_SLOTS 4096U
#define EXEC_GUARD_FALLBACK 0x000aff00U
unsigned int execstackgap(unsigned int, unsigned int);
unsigned int execguard(unsigned int);
struct filemap;
unsigned int execmapfind(const struct filemap *, unsigned int, unsigned int, unsigned int);
#endif
