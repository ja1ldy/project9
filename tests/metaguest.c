/* SPDX-License-Identifier: ISC */
#include <unistd.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
int shell_main(void) {
    char b[12];struct stat st;int a=open("/tmp/meta-file",O_RDWR),r=open("/tmp/meta-file",O_RDONLY);
    if(a<0 || r<0 || read(r,b,6)!=6 || memcmp(b,"hello\n",6))return 1;
    if(ftruncate(a,5) || fstat(r,&st) || st.st_size!=5 || read(r,b,1)!=0)return 2;
    if(ftruncate(a,8) || lseek(r,5,SEEK_SET)!=5 || read(r,b,3)!=3 || memcmp(b,"\0\0\0",3))return 3;
    if(ftruncate(a,0)!=-1 || ftruncate(a,65536)!=-1 || ftruncate(a,5))return 4;
    int w=open("/tmp/meta-file",O_WRONLY|O_APPEND);
    if(w<0 || write(w,"XYZ",3)!=3 || fsync(w) || close(w))return 5;
    if(chmod("/tmp/meta-file",0444) || write(a,"X",1)!=-1 || chmod("/tmp/meta-file",0600))return 6;
    if(rename("/tmp/meta-file","/tmp/meta-new") || open("/tmp/meta-file",O_RDONLY)!=-1 || fstat(r,&st) || st.st_size!=8 || (st.st_mode&0777)!=0600)return 7;
    if(close(a) || close(r))return 8;
    return puts("metaguest: append resize permissions rename descriptor refresh PASS")<0;
}
