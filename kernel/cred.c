/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "types.h"
#include "defs.h"
#include "param.h"
#include "mmu.h"
#include "proc.h"
#include "mode.h"
#include "p9abi.h"

static int
validid(int id)
{
  return id >= -1 && id <= ID_MAX;
}

static int
allowed(int id, int r, int e, int s)
{
  return id == -1 || id == r || id == e || id == s;
}

int
creduniform(struct proc *p)
{
  return p->uid == p->ruid && p->uid == p->suid &&
         p->gid == p->rgid && p->gid == p->sgid;
}

int
credinspect(struct proc *self, struct proc *target)
{
  return self == target ||
         (target->uid == self->uid && target->ruid == self->ruid &&
          target->suid == self->suid && target->gid == self->gid &&
          target->rgid == self->rgid && target->sgid == self->sgid &&
          !target->credchanged && creduniform(target) && creduniform(self) &&
          target->ngroups == self->ngroups &&
          !memcmp(target->groups, self->groups, sizeof(target->groups)));
}

int
credsignal(struct proc *sender, struct proc *target)
{
  return !sender->uid || sender->ruid == target->ruid ||
         sender->ruid == target->suid || sender->uid == target->ruid ||
         sender->uid == target->suid;
}

/* callers hold the process table lock */
int
credset(struct proc *p, int group, int r, int e, int s, int mode)
{
  int *real = group ? &p->rgid : &p->ruid;
  int *effective = group ? &p->gid : &p->uid;
  int *saved = group ? &p->sgid : &p->suid;
  int privileged = !p->uid;

  if(!validid(r) || !validid(e) || !validid(s) || (mode != CRED_RES && e < 0))
    return -P9_EINVAL;
  if(mode != CRED_RES){
    if(privileged)
      r = s = e;
    else {
      if(e != *real && e != *saved && !(mode == CRED_LEGACY && e == *effective))
        return -P9_EPERM;
      r = s = -1;
    }
  } else if(!privileged && (!allowed(r, *real, *effective, *saved) ||
            !allowed(e, *real, *effective, *saved) ||
            !allowed(s, *real, *effective, *saved)))
    return -P9_EPERM;

  if((r != -1 && r != *real) || (e != -1 && e != *effective) ||
     (s != -1 && s != *saved)){
    p->credchanged = 1;
    p->argvlen = 0;
    memset(p->argvdata, 0, PROCARGV_MAX);
  }
  /* preserve the legacy root to user primary group convention */
  if(mode == CRED_LEGACY && !group && privileged && e && !p->gid && !p->rgid && !p->sgid)
    p->gid = p->rgid = p->sgid = e;
  if(r != -1) *real = r;
  if(e != -1) *effective = e;
  if(s != -1) *saved = s;
  return 0;
}
