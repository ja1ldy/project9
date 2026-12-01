/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "types.h"
#include "defs.h"
#include "param.h"
#include "memlayout.h"
#include "mmu.h"
#include "proc.h"
#include "fs.h"
#include "stat.h"
#include "spinlock.h"
#include "sleeplock.h"
#include "file.h"
#include "account.h"
#include "mode.h"
#include "sha256.h"
#include "p9abi.h"
#include "p9records.h"
#include "disk.h"
#include "ext2.h"
#include "doas_policy.h"

#define ROUNDS 600000
#define FIRST_UID 1000
#define MAX_ACCOUNTS 64
#define DB "/etc/shadow"
#define TARGET_DB "/mnt/etc/shadow"
#define ROOT_NAME "root"

static struct sleeplock accounts;

void
accountinit(void)
{
  initsleeplock(&accounts, "accounts");
}

static void
wipe(void *p, uint n)
{
  volatile uchar *bytes = p;
  while(n--)
    *bytes++ = 0;
}

struct hmac {
  SHA256_CTX inner;
  SHA256_CTX outer;
};

static void
hmacinit(struct hmac *h, const uchar *key, uint len)
{
  uchar pad[64];
  int i;

  memset(pad, 0, sizeof(pad));
  if(len > sizeof(pad)){
    sha256_init(&h->inner);
    sha256_update(&h->inner, key, len);
    sha256_final(&h->inner, pad);
  } else {
    memmove(pad, key, len);
  }
  for(i = 0; i < sizeof(pad); i++)
    pad[i] ^= 0x36;
  sha256_init(&h->inner);
  sha256_update(&h->inner, pad, sizeof(pad));
  for(i = 0; i < sizeof(pad); i++)
    pad[i] ^= 0x36 ^ 0x5c;
  sha256_init(&h->outer);
  sha256_update(&h->outer, pad, sizeof(pad));
  wipe(pad, sizeof(pad));
}

static void
hmac(const struct hmac *h, const uchar *msg, uint len, uchar out[32])
{
  SHA256_CTX ctx = h->inner;

  sha256_update(&ctx, msg, len);
  sha256_final(&ctx, out);
  ctx = h->outer;
  sha256_update(&ctx, out, 32);
  sha256_final(&ctx, out);
  wipe(&ctx, sizeof(ctx));
}

static void
derive(const char *password, const struct account_record *r, uchar hash[32])
{
  struct hmac key;
  uchar block[ACCOUNT_SALT + 4], u[32];
  WORD words[8], result[8];
  uint i, j;

  hmacinit(&key, (const uchar*)password, strlen(password));
  memmove(block, r->salt, ACCOUNT_SALT);
  memset(block + ACCOUNT_SALT, 0, 3);
  block[ACCOUNT_SALT + 3] = 1;
  hmac(&key, block, sizeof(block), u);
  for(j = 0; j < 8; j++){
    __builtin_memcpy(&words[j], u + 4*j, sizeof(WORD));
    result[j] = words[j] = __builtin_bswap32(words[j]);
  }
  // u1 used the salt and block number each later round hashes a digest
  for(i = 1; i < r->rounds; i++){
    sha256_hmac_digest(&key.inner, words);
    sha256_hmac_digest(&key.outer, words);
    for(j = 0; j < 8; j++)
      result[j] ^= words[j];
    if((i & 4095) == 0)
      yield();
  }
  for(j = 0; j < 8; j++){
    WORD word = __builtin_bswap32(result[j]);
    __builtin_memcpy(hash + 4*j, &word, sizeof(word));
  }
  wipe(result, sizeof(result));
  wipe(words, sizeof(words));
  wipe(u, sizeof(u));
  wipe(&key, sizeof(key));
}

static int
matches(const char *password, struct account_record *r)
{
  uint diff = 0;
  int i;
  uchar hash[32];

  derive(password, r, hash);
  for(i = 0; i < sizeof(hash); i++)
    diff |= hash[i] ^ r->hash[i];
  wipe(hash, sizeof(hash));
  return diff == 0;
}

static void
newhash(const char *password, struct account_record *r,
        const struct account_header *header)
{
  struct hmac key;
  uchar input[ACCOUNT_SALT + sizeof(r->uid)], hash[32];

  hmacinit(&key, header->seed, sizeof(header->seed));
  memmove(input, &r->uid, sizeof(r->uid));
  memmove(input + sizeof(r->uid), r->salt, sizeof(r->salt));
  hmac(&key, input, sizeof(input), hash);
  memmove(r->salt, hash, sizeof(r->salt));
  r->rounds = ROUNDS;
  derive(password, r, r->hash);
  wipe(hash, sizeof(hash));
  wipe(&key, sizeof(key));
}

static int
validname(const char *name)
{
  int i;
  char c;

  if(*name < 'a' || *name > 'z')
    return 0;
  for(i = 1; (c = name[i]); i++)
    if(!(c >= 'a' && c <= 'z') && !(c >= '0' && c <= '9') && c != '_' && c != '-')
      return 0;
  return i < ACCOUNT_NAME;
}

static int
recordvalid(const struct account_record *r, uint off)
{
  if(r->supplementary_count > ACCOUNT_GROUPS)
    return 0;
  if(r->rounds != ROUNDS || r->name[ACCOUNT_NAME - 1] || !validname(r->name))
    return 0;
  if(off == BSIZE)
    return r->uid == 0 && strncmp(r->name, ROOT_NAME, ACCOUNT_NAME) == 0;
  if(off < 2 * BSIZE || off / BSIZE - 2 >= MAX_ACCOUNTS)
    return 0;
  return r->uid == FIRST_UID + off / BSIZE - 2 &&
         strncmp(r->name, ROOT_NAME, ACCOUNT_NAME) != 0;
}

static void
homepath(struct account_info *info, const struct account_record *r)
{
  safestrcpy(info->name, r->name, sizeof(info->name));
  if(r->uid == 0){
    safestrcpy(info->home, "/root", sizeof(info->home));
  } else {
    safestrcpy(info->home, "/home/", sizeof(info->home));
    safestrcpy(info->home + 6, r->name, ACCOUNT_NAME);
  }
}

static int
validdb(struct inode *ip, int target)
{
  if(ip->type != T_FILE || ip->uid || ip->gid || (ip->flags & I_SYMLINK))
    return 0;
  if(target)
    return ip->dev == INSTALLDEV && ip->mode == 0;
  return ip->dev == ROOTDEV && (ip->flags & I_SHADOW);
}

// the account lock covers lookup hashing and update
// keep the disk transaction short so other files can be used during hashing
static int
lookup(int target, const char *name, int uid, struct account_record *r,
       struct account_header *header, uint *off)
{
  struct inode *ip;
  int result = -1;
  uint pos;

  begin_op();
  if((ip = nameinofollow(target ? TARGET_DB : DB)) == 0)
    goto end;
  ilock(ip);
  if(!validdb(ip, target) ||
     ip->size < BSIZE || ip->size % BSIZE ||
     ip->size > (MAX_ACCOUNTS + 2) * BSIZE ||
     readi(ip, (char*)header, 0, BSIZE) != BSIZE)
    goto put;
  for(pos = BSIZE; pos < ip->size; pos += BSIZE){
    if(readi(ip, (char*)r, pos, BSIZE) != BSIZE ||
       !recordvalid(r, pos))
      goto put;
    if((name && strncmp(name, r->name, ACCOUNT_NAME) == 0) || (!name && uid == r->uid)){
      result = 1;
      break;
    }
  }
  *off = pos;
  if(result != 1)
    result = 0;
put:
  iunlockput(ip);
end:
  end_op();
  return result;
}

static int
saverecord(int target, const struct account_record *r, uint off)
{
  struct inode *ip;
  int result = -1;

  if(off < BSIZE || off % BSIZE ||
     off > (MAX_ACCOUNTS + 1) * BSIZE || !recordvalid(r, off))
    return -1;
  if((ip = nameinofollow(target ? TARGET_DB : DB)) != 0){
    ilock(ip);
    if(validdb(ip, target) &&
       ip->size >= BSIZE && ip->size % BSIZE == 0 &&
       ip->size <= (MAX_ACCOUNTS + 2) * BSIZE && off <= ip->size &&
       writei(ip, (char*)r, off, BSIZE) == BSIZE)
      result = 0;
    iunlockput(ip);
  }
  return result;
}

static int
save(int target, const struct account_record *r, uint off)
{
  int result;

  begin_op();
  result = saverecord(target, r, off);
  end_op();
  return result;
}

static int
doas_group(void *context, uint gid)
{
  return procgroup(context, gid);
}

int
doas_authorize(const char *path, char **argv, const char *password)
{
  struct proc *p = myproc();
  struct account_header header;
  struct account_record record;
  struct inode *ip;
  char *policy;
  uint off;
  int permitted = 0, n = -1;

  if(!doas_path(path)) return -1;
  if(!p->uid) return 0;
  if(!ttyforeground() || !(policy = kalloc())) return -1;
  acquiresleep(&accounts);
  if(lookup(0, 0, p->uid, &record, &header, &off) != 1) goto end;
  begin_op();
  ip = trustedpath("/etc/doas.conf");
  if(ip){
    ilock(ip);
    if(ip->type == T_FILE && !ip->uid && !(ip->mode & 0022) && ip->size <= DOAS_RULE_MAX){
      n = readi(ip, policy, 0, ip->size);
      if(n != ip->size) n = -1;
    }
    iunlockput(ip);
  }
  end_op();
  if(n < 0) goto end;
  for(int i = 0; i < n; i++) if(!policy[i]) goto end;
  policy[n] = 0;
  if(doas_policy(policy, record.name, path, argv, doas_group, p) == 1 && matches(password, &record))
    permitted = 1;
end:
  wipe(&record, sizeof(record));
  wipe(&header, sizeof(header));
  wipe(policy, PGSIZE);
  kfree(policy);
  releasesleep(&accounts);
  return permitted ? 0 : -1;
}

int
sys_accountinfo(void)
{
  struct account_header header;
  struct account_record record;
  struct account_info info;
  char *dst;
  uint off;
  int uid, found;

  if(argint(0, &uid) < 0 || uid < 0 || uid > ID_MAX ||
     argptrwrite(1, &dst, sizeof(info)) < 0)
    return -1;
  acquiresleep(&accounts);
  found = lookup(0, 0, uid, &record, &header, &off);
  releasesleep(&accounts);
  if(found == 1){
    memset(&info, 0, sizeof(info));
    homepath(&info, &record);
    memmove(dst, &info, sizeof(info));
  }
  wipe(&record, sizeof(record));
  wipe(&header, sizeof(header));
  return found == 1 ? 0 : -1;
}

int
sys_account(void)
{
  struct account_header header;
  struct account_record record;
  struct account_info info;
  struct inode *dir;
  int mode, len, found, result = -1, uid = myproc()->uid;
  uint gid = 0;
  uint off;
  char *name, *old, *new;
  char targethome[sizeof("/mnt") + sizeof(info.home)];
  const char *home;
  int target;

  if(argint(0, &mode) < 0 || (len = argstrn(1, &name, ACCOUNT_NAME)) < 0 ||
     len >= ACCOUNT_NAME || (len = argstrn(2, &old, ACCOUNT_PASSWORD)) < 0 ||
     len >= ACCOUNT_PASSWORD || (len = argstrn(3, &new, ACCOUNT_PASSWORD)) < 0 ||
     len >= ACCOUNT_PASSWORD)
    return -1;
  target = !!(mode & ACCOUNT_TARGET);
  mode &= ~ACCOUNT_TARGET;
  if(mode < ACCOUNT_VERIFY || mode > ACCOUNT_SETUP ||
     (target && (uid || !diskislive() || !ext2host(INSTALLDEV) ||
                 (mode != ACCOUNT_SETUP && mode != ACCOUNT_ADD))))
    return -1;
  if((mode != ACCOUNT_CHANGE && uid != 0) ||
     (mode == ACCOUNT_VERIFY && !ttyforeground()) ||
     (mode == ACCOUNT_CHANGE && uid != 0 && *name) ||
     (mode != ACCOUNT_VERIFY && len < ACCOUNT_MIN_PASSWORD) ||
     ((mode == ACCOUNT_ADD || *name) && !validname(name)))
    return -1;

  if(mode == ACCOUNT_ADD && *old){
    while(*old){
      uint digit = *old++ - '0';
      if(digit > 9 || gid > (ID_MAX - digit) / 10)
        return -1;
      gid = gid * 10 + digit;
    }
    if(gid == 0)
      return -1;
  }

  acquiresleep(&accounts);
  found = lookup(target, *name ? name : 0, uid, &record, &header, &off);
  if(found < 0)
    goto end;

  switch(mode){
  case ACCOUNT_VERIFY:
    if(!*name)
      break;
    if(found == 0){
      // hash unknown users too so the response time gives less away
      memset(&record, 0, sizeof(record));
      record.rounds = ROUNDS;
      matches(old, &record);
    } else if(matches(old, &record)){
      result = record.uid;
    }
    break;
  case ACCOUNT_CHANGE:
    if(found == 1 && (uid == 0 || matches(old, &record))){
      newhash(new, &record, &header);
      result = save(target, &record, off);
    }
    break;
  case ACCOUNT_SETUP:
    if(!ttyforeground() || off != BSIZE || found ||
       strncmp(name, ROOT_NAME, ACCOUNT_NAME) != 0)
      break;
    memset(&record, 0, sizeof(record));
    safestrcpy(record.name, ROOT_NAME, sizeof(record.name));
    newhash(new, &record, &header);
    result = save(target, &record, off);
    break;
  case ACCOUNT_ADD:
    if(found || off < 2 * BSIZE || off / BSIZE > MAX_ACCOUNTS)
      break;
    memset(&record, 0, sizeof(record));
    record.uid = FIRST_UID + off / BSIZE - 2;
    record.group[0] = gid;
    record.group[1] = gid >> 8;
    safestrcpy(record.name, name, sizeof(record.name));
    newhash(new, &record, &header);
    homepath(&info, &record);
    home = info.home;
    if(target){
      safestrcpy(targethome, "/mnt", sizeof(targethome));
      safestrcpy(targethome+4, info.home, sizeof(targethome)-4);
      home = targethome;
    }
    begin_op();
    // create the home directory and account in the same transaction
    dir = create((char*)home, T_DIR, record.uid, gid ? gid : record.uid, 0700, 1, 0);
    if(dir){
      iunlockput(dir);
      result = saverecord(target, &record, off);
    }
    if(dir && result < 0)
      remove_path((char*)home, 1);
    end_op();
    break;
  }
end:
  releasesleep(&accounts);
  wipe(&record, sizeof(record));
  wipe(&header, sizeof(header));
  return result;
}

int
sys_accountgid(void)
{
  struct account_header header;
  struct account_record record;
  uint off;
  int uid, result = -1;

  if(argint(0, &uid) < 0 || uid < 0 || uid > ID_MAX)
    return -1;
  acquiresleep(&accounts);
  if(lookup(0, 0, uid, &record, &header, &off) == 1){
    result = record.group[0] | record.group[1] << 8;
    if(result == 0)
      result = uid;
  }
  releasesleep(&accounts);
  wipe(&record, sizeof(record));
  wipe(&header, sizeof(header));
  return result;
}

int
sys_accountgroups(void)
{
  struct account_header header;
  struct account_record record;
  uint groups[ACCOUNT_GROUPS], off;
  int uid, n, update, result = -P9_ENOENT;
  char *data = 0;

  if(argint(0, &uid) < 0 || uid < 0 || uid > ID_MAX ||
     argint(1, &n) < 0 || n < 0 || n > ACCOUNT_GROUPS ||
     argint(3, &update) < 0 || (update != 0 && update != 1))
    return -P9_EINVAL;
  if(update && myproc()->uid)
    return -P9_EPERM;
  if(n && (update ? argptr(2, &data, n*sizeof(uint)) :
                    argptrwrite(2, &data, n*sizeof(uint))) < 0)
    return -P9_EFAULT;
  if(update && n){
    memmove(groups, data, n*sizeof(uint));
    for(int i = 0; i < n; i++){
      if(groups[i] > ID_MAX)
        return -P9_EINVAL;
      for(int j = 0; j < i; j++)
        if(groups[i] == groups[j])
          return -P9_EINVAL;
    }
  }
  acquiresleep(&accounts);
  if(lookup(0, 0, uid, &record, &header, &off) == 1){
    if(update){
      record.supplementary_count = n;
      memset(record.supplementary, 0, sizeof(record.supplementary));
      for(int i = 0; i < n; i++){
        record.supplementary[i*2] = groups[i];
        record.supplementary[i*2+1] = groups[i] >> 8;
      }
      result = save(0, &record, off) == 0 ? 0 : -P9_EIO;
    } else if(n < record.supplementary_count){
      result = n == 0 ? record.supplementary_count : -P9_EINVAL;
    } else {
      result = record.supplementary_count;
      for(int i = 0; i < result; i++)
        groups[i] = record.supplementary[2*i] | record.supplementary[2*i+1]<<8;
      if(result)
        memmove(data, groups, result*sizeof(uint));
    }
  }
  releasesleep(&accounts);
  wipe(&record, sizeof(record));
  wipe(&header, sizeof(header));
  return result;
}

int
sys_pwlookup(void)
{
  struct account_header header;
  struct account_record record;
  struct account_info info;
  struct p9_pwrecord pub;
  char *name = 0, *dst;
  int uid, found;
  uint off;
  if(argint(0, &uid) < 0 || uid < -1 || uid > ID_MAX ||
     argptrwrite(2, &dst, sizeof(pub)) < 0)
    return -P9_EINVAL;
  if(uid == -1){
    int len = argstrn(1, &name, ACCOUNT_NAME);
    if(len <= 0 || len >= ACCOUNT_NAME || !validname(name))
      return -P9_ENOENT;
  }
  acquiresleep(&accounts);
  found = lookup(0, name, uid, &record, &header, &off);
  releasesleep(&accounts);
  if(found == 1){
    memset(&info, 0, sizeof(info));
    memset(&pub, 0, sizeof(pub));
    homepath(&info, &record);
    pub.uid = record.uid;
    pub.gid = record.group[0] | record.group[1]<<8;
    if(!pub.gid) pub.gid = pub.uid;
    safestrcpy(pub.name, info.name, sizeof(pub.name));
    safestrcpy(pub.home, info.home, sizeof(pub.home));
    memmove(dst, &pub, sizeof(pub));
  }
  wipe(&record, sizeof(record));
  wipe(&header, sizeof(header));
  return found == 1 ? 0 : found == 0 ? -P9_ENOENT : -P9_EIO;
}

/* derive a fresh installation salt without exposing the source account seed */
int
account_install_seed(const void *context, uint len, uchar *out)
{
  struct account_header header;
  struct inode *ip;
  struct hmac key;
  struct timeval tv;
  uchar material[32];
  SHA256_CTX hash;
  static uint sequence;
  int ok = -1;

  acquiresleep(&accounts);
  begin_op();
  if((ip = namei(DB)) != 0){
    ilock(ip);
    if(ip->type == T_FILE && (ip->flags & I_SHADOW) &&
       readi(ip, (char*)&header, 0, BSIZE) == BSIZE)
      ok = 0;
    iunlockput(ip);
  }
  end_op();
  if(!ok){
    memset(&tv, 0, sizeof(tv));
    rtcgettime(&tv);
    sequence++;
    sha256_init(&hash);
    sha256_update(&hash, context, len);
    sha256_update(&hash, (uchar*)&tv, sizeof(tv));
    sha256_update(&hash, (uchar*)&sequence, sizeof(sequence));
    uint now = ticks;
    sha256_update(&hash, (uchar*)&now, sizeof(now));
    sha256_final(&hash, material);
    hmacinit(&key, header.seed, sizeof(header.seed));
    hmac(&key, material, sizeof(material), out);
    wipe(&key, sizeof(key));
    wipe(material, sizeof(material));
  }
  wipe(&header, sizeof(header));
  releasesleep(&accounts);
  return ok;
}
