/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include <errno.h>
#include <pwd.h>
#include <unistd.h>
#include <string.h>
#include <project9/p9records.h>

extern int pwlookup(int, const char *, struct p9_pwrecord *);
static struct passwd entry;
static char storage[64];

static int
lookup(int uid, const char *name, struct passwd *pw, char *buf,
       size_t len, struct passwd **result)
{
  struct p9_pwrecord r;
  const char *fields[5];
  char *ptr[5];
  size_t need = 0;
  *result = 0;
  int code = pwlookup(uid, name, &r);
  if(code == -ENOENT) return 0;
  if(code < 0) return -code;
  fields[0] = r.name;
  fields[1] = "*";
  fields[2] = "";
  fields[3] = r.home;
  fields[4] = "/bin/pksh";
  for(int i = 0; i < 5; i++) need += strlen(fields[i])+1;
  if(need > len) return ERANGE;
  for(int i = 0; i < 5; i++){
    size_t n = strlen(fields[i])+1;
    ptr[i] = buf;
    memcpy(buf, fields[i], n);
    buf += n;
  }
  *pw = (struct passwd){ptr[0], ptr[1], r.uid, r.gid, ptr[2], ptr[3], ptr[4]};
  *result = pw;
  return 0;
}

int
getpwnam_r(const char *name, struct passwd *pw, char *buf, size_t len,
           struct passwd **result)
{
  if(!name){ *result = 0; return EINVAL; }
  return lookup(-1, name, pw, buf, len, result);
}

int
getpwuid_r(uid_t uid, struct passwd *pw, char *buf, size_t len,
           struct passwd **result)
{
  if(uid > 65535){ *result = 0; return 0; }
  return lookup(uid, 0, pw, buf, len, result);
}

struct passwd *
getpwnam(const char *name)
{
  struct passwd *result;
  int code = getpwnam_r(name, &entry, storage, sizeof(storage), &result);
  if(code) errno = code;
  return result;
}

struct passwd *
getpwuid(uid_t uid)
{
  struct passwd *result;
  int code = getpwuid_r(uid, &entry, storage, sizeof(storage), &result);
  if(code) errno = code;
  return result;
}

static unsigned pw_index;
void setpwent(void) { pw_index = 0; }
void endpwent(void) { pw_index = 0; }
struct passwd *getpwent(void)
{
  while(pw_index <= 64){
    unsigned uid = pw_index ? 999 + pw_index : 0;
    struct passwd *p = getpwuid(uid);
    pw_index++;
    if(p) return p;
  }
  return 0;
}
char *getlogin(void)
{
  struct passwd *p = getpwuid(getuid());
  return p ? p->pw_name : 0;
}
