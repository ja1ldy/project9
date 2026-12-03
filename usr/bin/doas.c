/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "types.h"
#include "user.h"
#include "account.h"
#include "stat.h"
#include "fs.h"
#include "doas_command.h"
#include "p9abi.h"

static int
trustedcandidate(const char *path)
{
  struct statx st;
  return statx(path, &st) == 0 && st.st.type == T_FILE &&
         !st.uid && !(st.mode & 0022) && (st.mode & 0111);
}

int
main(int argc, char **argv)
{
  char password[ACCOUNT_PASSWORD] = {0}, path[P9_PATH_MAX];
  char *shell[] = {"/bin/pksh", 0};
  char **command;
  int i = 1, result;
  if(i < argc && !strcmp(argv[i], "-u")){
    if(++i == argc || strcmp(argv[i++], "root")) goto usage;
  }
  if(i < argc && !strcmp(argv[i], "-s")){
    if(i+1 != argc) goto usage;
    command = shell;
  } else {
    if(i < argc && !strcmp(argv[i], "--")) i++;
    if(i == argc || argv[i][0] == '-') goto usage;
    command = argv+i;
  }
  if(doas_resolve(command[0], path, sizeof(path), trustedcandidate) < 0){
    printf(2, "doas: command not found in trusted search path\n");
    return 1;
  }
  if(getuid() && readpassword("doas password: ", password) < 0){
    scrub(password, sizeof(password));
    return 1;
  }
  result = doas(path, command, password);
  scrub(password, sizeof(password));
  if(result == -P9_EACCES)
    printf(2, "doas: access denied (check password, policy and command permissions)\n");
  else if(result == -P9_ENOTTY)
    printf(2, "doas: use the foreground console\n");
  else if(result < 0)
    printf(2, "doas: trusted executable could not be started (%d)\n", -result);
  return result < 0 ? 1 : 0;
usage:
  printf(2, "usage: doas [-u root] [--] command [argument ...]\n       doas [-u root] -s\n");
  return 2;
}
