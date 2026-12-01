/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#ifndef P9_UNVEIL_H
#define P9_UNVEIL_H
#define UNVEIL_MAX 8
struct inode;
struct proc;
struct unveilrule {
  struct inode *ip;
  unsigned int mask;
};
int unveilperm(struct proc *, struct inode *, int);
int unveiladd(struct proc *, struct inode *, unsigned int);
int unveilallows(int, int);
void unveilclone(struct proc *, struct proc *);
void unveilfree(struct proc *);
#endif
