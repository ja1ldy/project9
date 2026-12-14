/* SPDX-License-Identifier: ISC */
#include "unistd.h"
#include "string.h"
char *optarg;int optind=1,opterr=1,optopt,optreset;
int getopt(int argc,char *const argv[],const char *options){static const char *next;optarg=0;
    if(optreset||optind==0){next=0;optind=1;optreset=0;}
    if(!next||!*next){if(optind>=argc||argv[optind][0]!='-'||!argv[optind][1])return -1;if(!strcmp(argv[optind],"--")){++optind;return -1;}next=argv[optind++]+1;}
    unsigned char c=*next++;optopt=c;const char *p=strchr(options,c);if(!p||c==':')return '?';
    if(p[1]==':'){if(*next){optarg=(char *)next;next=0;}else if(optind<argc){optarg=argv[optind++];next=0;}else return *options==':'?':':'?';}return c;
}
