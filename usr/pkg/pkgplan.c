/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "format.h"
#include <stdio.h>
#include <string.h>

int
main(int argc, char **argv)
{
  struct package pkg;
  if(argc!=6 && argc!=7){
    fprintf(stderr,"usage: pkgplan channel key signature index name [archive]\n");return 2;
  }
  if(pkgindex(argv[1],argv[2],argv[3],argv[4],argv[5],&pkg)<0){
    fprintf(stderr,"pkgplan: signature, index, expiry or package rejected\n");return 1;
  }
  if(strcmp(pkg.deps,"-")){
    fprintf(stderr,"pkgplan: dependency installation is not implemented\n");return 1;
  }
  if(argc==7 && pkgarchive(argv[6],&pkg)<0){
    fprintf(stderr,"pkgplan: archive or manifest rejected\n");return 1;
  }
  printf("%s-%s-i386.tar.gz\n",pkg.name,pkg.version);
  return 0;
}
