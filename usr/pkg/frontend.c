/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include <stdio.h>
#include <signal.h>
#include <sys/stat.h>
#include <unistd.h>

#define SCRIPT "/usr/libexec/pkg/" PKG_COMMAND

static int
trusted(const char *path, dev_t dev, int directory)
{
  struct stat st;
  return lstat(path,&st)==0 && st.st_dev==dev && st.st_uid==0 &&
    !(st.st_mode&0022) && (directory?S_ISDIR(st.st_mode):S_ISREG(st.st_mode));
}

int
main(int argc, char **argv)
{
  struct stat root;
  char *args[32], *env[] = {"PATH=/bin:/usr/bin", "HOME=/root", "USER=root", "LOGNAME=root", "SHELL=/bin/pksh", NULL};
  if(geteuid()!=0){
    fprintf(stderr,"%s: root required (use doas %s)\n",PKG_COMMAND,PKG_COMMAND);
    return 1;
  }
  if(argc<1 || argc>=31){fprintf(stderr,"%s: too many arguments\n",PKG_COMMAND);return 2;}
  if(lstat("/",&root)<0 || !trusted("/",root.st_dev,1) ||
     !trusted("/usr",root.st_dev,1) || !trusted("/usr/libexec",root.st_dev,1) ||
     !trusted("/usr/libexec/pkg",root.st_dev,1) || !trusted(SCRIPT,root.st_dev,0) ||
     !trusted("/bin",root.st_dev,1) || !trusted("/bin/pksh",root.st_dev,0)){
    fprintf(stderr,"%s: untrusted or missing system frontend\n",PKG_COMMAND);
    return 1;
  }
  args[0]="/bin/pksh";
  args[1]=SCRIPT;
  for(int i=1;i<argc;i++)args[i+1]=argv[i];
  args[argc+1]=NULL;
  /* keep the shell alive to clean its work directory after a child is interrupted */
  if(signal(SIGINT,SIG_IGN)==SIG_ERR){
    fprintf(stderr,"%s: cannot configure cancellation\n",PKG_COMMAND);
    return 1;
  }
  execve(args[0],args,env);
  fprintf(stderr,"%s: cannot execute system frontend\n",PKG_COMMAND);
  return 1;
}
