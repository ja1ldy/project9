/* SPDX-License-Identifier: ISC */
#include "extract.h"
#include <stdio.h>
int main(int argc,char **argv){if(argc!=3){fprintf(stderr,"usage: setextract archive.tgz directory\n");return 2;}if(!extract_set(argv[1],argv[2])){fprintf(stderr,"setextract: invalid archive or failed filesystem operation\n");return 1;}return 0;}
