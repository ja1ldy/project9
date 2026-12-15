/* SPDX-License-Identifier: ISC */
#include <unistd.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <errno.h>
int shell_main(void) {
    const char *p="/tmp/alloc-file",*d="/tmp/alloc-dir",*q="/tmp/alloc-dir/file";
    int fd=open(p,O_RDWR|O_CREAT|O_EXCL,0644u);struct stat st;char b[8];
    if(fd<0 || fstat(fd,&st) || st.st_size || write(fd,"hello",5)!=5 || lseek(fd,0,SEEK_SET) || read(fd,b,5)!=5 || memcmp(b,"hello",5))return 1;
    if(open(p,O_RDONLY|O_CREAT|O_EXCL,0644u)!=-1 || unlink(p)!=-1 || ftruncate(fd,0) || fstat(fd,&st) || st.st_size || close(fd))return 2;
    fd=open(p,O_WRONLY|O_TRUNC);if(fd<0 || write(fd,"again",5)!=5 || close(fd) || unlink(p))return 3;
    if(mkdir(d,0755) || chdir(d) || rmdir(d)!=-1 || chdir("/tmp"))return 4;
    fd=open(q,O_RDWR|O_CREAT,0600u);if(fd<0 || write(fd,"test",4)!=4 || close(fd) || rmdir(d)!=-1 || rename(q,"/tmp/moved") || rename("/tmp/moved","/tmp/alloc-dir/renamed") || unlink("/tmp/alloc-dir/renamed") || rmdir(d))return 5;
    if(open(p,O_RDONLY)!=-1 || open(d,O_RDONLY)!=-1 || open("/etc/forbidden",O_WRONLY|O_CREAT,0644u)!=-1)return 6;
    /* cross a block boundary and verify truncation and zero filling */
    static char chunk[1024];
    for(unsigned i=0;i<sizeof(chunk);++i)chunk[i]=(char)(i%251+1);
    fd=open(p,O_RDWR|O_CREAT|O_EXCL,0600u);
    if(fd<0 || ftruncate(fd,16385) || fstat(fd,&st) || st.st_size!=16385)return 7;
    if(lseek(fd,8190,SEEK_SET)!=8190){printf("fsallocguest: cross block seek errno %d\n",errno);return 8;}
    if(write(fd,chunk,sizeof(chunk))!=sizeof(chunk)){printf("fsallocguest: cross block write errno %d\n",errno);return 8;}
    if(fsync(fd)){printf("fsallocguest: cross block sync errno %d\n",errno);return 8;}
    if(lseek(fd,8190,SEEK_SET)!=8190 || read(fd,b,sizeof(b))!=sizeof(b) || memcmp(b,chunk,sizeof(b)))return 9;
    if(ftruncate(fd,8192) || ftruncate(fd,16385) || lseek(fd,8190,SEEK_SET)!=8190 || read(fd,b,sizeof(b))!=sizeof(b) || memcmp(b,chunk,2))return 10;
    for(unsigned i=2;i<sizeof(b);++i)if(b[i])return 11;
    if(close(fd) || rename(p,"/tmp/multiblock") || unlink("/tmp/multiblock"))return 12;
    puts("fsallocguest: direct block growth and reclaim PASS");
    return puts("fsallocguest: create truncate mkdir unlink rmdir and open flags PASS")<0;
}
