/* SPDX-License-Identifier: ISC */
#include "../usr/sbin/ffs/extract.h"
int main(int argc,char **argv){return argc!=3?2:!extract_install_set(argv[1],argv[2]);}
