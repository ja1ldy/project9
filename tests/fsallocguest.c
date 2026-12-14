/* SPDX-License-Identifier: ISC */
#include <unistd.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
int shell_main(void) {
    const char *p="/tmp/alloc-file",*d="/tmp/alloc-dir",*q="/tmp/alloc-dir/file";
    int fd=open(p,O_RDWR|O_CREAT|O_EXCL,0644u);struct stat st;char b[8];
    if(fd<0 || fstat(fd,&st) || st.st_size || write(fd,"hello",5)!=5 || lseek(fd,0,SEEK_SET) || read(fd,b,5)!=5 || memcmp(b,"hello",5))return 1;
    if(open(p,O_RDONLY|O_CREAT|O_EXCL,0644u)!=-1 || unlink(p)!=-1 || ftruncate(fd,0) || fstat(fd,&st) || st.st_size || close(fd))return 2;
    fd=open(p,O_WRONLY|O_TRUNC);if(fd<0 || write(fd,"again",5)!=5 || close(fd) || unlink(p))return 3;
    if(mkdir(d,0755) || chdir(d) || rmdir(d)!=-1 || chdir("/tmp"))return 4;
    fd=open(q,O_RDWR|O_CREAT,0600u);if(fd<0 || write(fd,"test",4)!=4 || close(fd) || rmdir(d)!=-1 || rename(q,"/tmp/moved") || rename("/tmp/moved","/tmp/alloc-dir/renamed") || unlink("/tmp/alloc-dir/renamed") || rmdir(d))return 5;
    if(open(p,O_RDONLY)!=-1 || open(d,O_RDONLY)!=-1 || open("/etc/forbidden",O_WRONLY|O_CREAT,0644u)!=-1)return 6;
    return puts("fsallocguest: create truncate mkdir unlink rmdir and open flags PASS")<0;
}
