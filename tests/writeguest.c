/* SPDX-License-Identifier: ISC */
#include <unistd.h>
#include <fcntl.h>
#include <string.h>
#include <stdio.h>
int shell_main(void) {
    char b[8];int fd=open("/tmp/write-test",O_RDWR);
    if(fd<0)return 1;
    if(read(fd,b,6)!=6 || memcmp(b,"hello\n",6) || lseek(fd,1,SEEK_SET)!=1 || write(fd,"XYZ",3)!=3 || fsync(fd) || close(fd))return 2;
    fd=open("/tmp/write-test",O_RDONLY);if(fd<0 || read(fd,b,6)!=6 || memcmp(b,"hXYZo\n",6) || write(fd,"!",1)!=-1 || errno!=EBADF || close(fd))return 3;
    fd=open("/tmp/write-test",O_WRONLY);if(fd<0 || read(fd,b,1)!=-1 || errno!=EBADF || lseek(fd,6,SEEK_SET)!=6 || write(fd,"!",1)!=-1 || errno!=ENOSPC || close(fd))return 4;
    if(open("/bin/sh",O_WRONLY)!=-1 || errno!=EACCES)return 5;
    sync();return puts("writeguest: overwrite permissions bounds and flush PASS")<0;
}
