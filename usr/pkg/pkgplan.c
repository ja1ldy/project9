/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "format.h"
#include <stdio.h>
#include <string.h>

volatile sig_atomic_t pkgcancelled;

static void
cancel(int sig)
{
  (void)sig;
  pkgcancelled=1;
}

int
main(int argc, char **argv)
{
  struct sigaction action={.sa_handler=cancel};
  if(sigemptyset(&action.sa_mask)<0 || sigaction(SIGINT,&action,NULL)<0 ||
     sigaction(SIGTERM,&action,NULL)<0 || sigaction(SIGHUP,&action,NULL)<0){
    fprintf(stderr,"pkgplan: cannot configure cancellation\n");return 1;
  }
  struct package pkg;
  struct repository repo;
  if(argc>1 && (!strcmp(argv[1],"-c") || !strcmp(argv[1],"-d"))){
    int remove=!strcmp(argv[1],"-d");
    if(argc>3 || (remove && argc!=3)){fprintf(stderr,"usage: pkg_check [name] or pkg_delete name\n");return 2;}
    if(pkgoperate(argc==3?argv[2]:0,remove)<0){fprintf(stderr,"pkgplan: package check or removal failed\n");return 1;}
    return 0;
  }
  if(argc>1 && !strcmp(argv[1],"-q")){
    int raw=argc==4 && !strcmp(argv[2],"-m");
    if((argc>3 && !raw) || (argc==3 && !strcmp(argv[2],"-m"))){fprintf(stderr,"usage: pkg_info [-m] [name]\n");return 2;}
    if(pkginfo(argc>=3?argv[raw?3:2]:0,raw)<0){fprintf(stderr,"pkg_info: database unavailable or package not found\n");return 1;}
    return 0;
  }
  int install=argc>1 && !strcmp(argv[1],"-i");
  if(install){argc--;argv++;}
  int state=argc>1 && !strcmp(argv[1],"-s");
  if(state){argc--;argv++;}
  if((argc!=6 && argc!=7) || (install && (!state || argc!=7))){
    fprintf(stderr,"usage: pkgplan [-i] [-s] channel key signature index name [archive]\n");return 2;
  }
  if(pkgindex(argv[1],argv[2],argv[3],argv[4],argv[5],&pkg,&repo)<0){
    fprintf(stderr,"pkgplan: signature, index, expiry or package rejected\n");return 1;
  }
  if(strcmp(pkg.deps,"-")){
    fprintf(stderr,"pkgplan: dependency installation is not implemented\n");return 1;
  }
  if(pkgcancelled)return 130;
  if(state && pkgstate(argv[1],&repo,install)<0){
    fprintf(stderr,"pkgplan: repository rollback or state rejected\n");return 1;
  }
  if(argc==6)fprintf(stderr,"pkgplan: %s-%s, i386, %lu bytes, repository generation %lu\n",pkg.name,pkg.version,pkg.bytes,repo.generation);
  int r=pkgcancelled?-1:argc==7?pkgarchive(argv[6],&pkg,install):0;
  if(install && pkgstatefinish()<0)r=-1;
  if(r<0){
    if(pkgcancelled){fprintf(stderr,"pkgplan: interrupted; any retained transaction must be inspected before retrying\n");return 130;}
    fprintf(stderr,"pkgplan: archive, manifest or installation rejected\n");return 1;
  }
  printf("%s-%s-i386.tar.gz\n",pkg.name,pkg.version);
  return 0;
}
