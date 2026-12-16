/* SPDX-License-Identifier: ISC */
#include "ffs_tools.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <time.h>
#ifndef P9_FFS_HOST
#include <sys/ioctl.h>
#include <sys/mount.h>
#endif
static int transfer(void *arg,uint64_t sector,unsigned count,void *buf,int writing){
    int fd=*(int *)arg;if(sector>INT64_MAX/512||lseek(fd,(off_t)(sector*512),SEEK_SET)!=(off_t)(sector*512))return 0;
    unsigned char *p=buf;size_t left=(size_t)count*512;
    while(left){ssize_t n=writing?write(fd,p,left):read(fd,p,left);if(n<=0||(size_t)n>left)return 0;p+=n;left-=n;}return 1;
}
static int rd(void *arg,uint64_t n,uint8_t *p){return transfer(arg,n,1,p,0);}
static int wr(void *arg,uint64_t n,const uint8_t *p){return transfer(arg,n,1,(void *)p,1);}
static int rd_many(void *arg,uint64_t n,unsigned count,uint8_t *p){return transfer(arg,n,count,p,0);}
static int wr_many(void *arg,uint64_t n,unsigned count,const uint8_t *p){return transfer(arg,n,count,(void *)p,1);}
static int flush(void *arg){return fsync(*(int *)arg)==0;}
static void progress(unsigned done,unsigned total){
    printf("\rInitializing cylinder groups: %u/%u (%u%%)",done,total,(unsigned)((uint64_t)done*100/total));
    if(done==total)putchar('\n');
    fflush(stdout);
}
static int usage(const char *cmd){
    if(!strcmp(cmd,"newfs"))fprintf(stderr,"usage: newfs [-O 1|2] [-I] -y device\n");
    else if(!strcmp(cmd,"fsck_ffs"))fprintf(stderr,"usage: fsck_ffs [-n|-y] device\n");
    else if(!strcmp(cmd,"mount"))fprintf(stderr,"usage: mount [-r|-w] device directory\n");
    else fprintf(stderr,"usage: umount directory\n");
    return 2;
}
int main(int argc,char **argv){
    const char *cmd=strrchr(argv[0],'/');cmd=cmd?cmd+1:argv[0];
#ifndef P9_FFS_HOST
    if(!strcmp(cmd,"mount")){int i=1,rw=0;if(i<argc&&argv[i][0]=='-'){if(!strcmp(argv[i],"-w"))rw=1;else if(strcmp(argv[i],"-r"))return usage(cmd);++i;}if(argc-i!=2)return usage(cmd);if(p9_mount(argv[i],argv[i+1],rw)<0){perror("mount");return 1;}return 0;}
    if(!strcmp(cmd,"umount")){if(argc!=2)return usage(cmd);if(p9_umount(argv[1])<0){perror("umount");return 1;}return 0;}
#endif
    int formatting=!strcmp(cmd,"newfs"),writing=0,i=1,defer_check=0;unsigned format=2;
    if(!formatting&&strcmp(cmd,"fsck_ffs"))return usage(cmd);
    while(i<argc&&argv[i][0]=='-'){
        if(!strcmp(argv[i],"-y"))writing=1;
        else if(formatting&&!strcmp(argv[i],"-I"))defer_check=1;
        else if(!formatting&&!strcmp(argv[i],"-n"))writing=0;
        else if(formatting&&!strcmp(argv[i],"-O")&&i+1<argc){++i;if(!strcmp(argv[i],"1"))format=1;else if(!strcmp(argv[i],"2"))format=2;else return usage(cmd);}
        else return usage(cmd);
        ++i;
    }
    if(argc-i!=1||(formatting&&!writing))return usage(cmd);
    int fd=open(argv[i],writing?O_RDWR:O_RDONLY);if(fd<0){perror(argv[i]);return 1;}
    uint64_t sectors=0;
#ifdef P9_FFS_HOST
    struct stat st;if(fstat(fd,&st)<0||!S_ISREG(st.st_mode)||st.st_size<0||st.st_size%512){fprintf(stderr,"regular aligned image required\n");close(fd);return 1;}sectors=(uint64_t)st.st_size/512;
#else
    struct p9_disk_geometry g;if(ioctl(fd,P9_DIOCGINFO,&g)<0||g.sector_size!=512||g.mounted||(writing&&!g.writable)){fprintf(stderr,"unmounted compatible disk device required\n");close(fd);return 1;}sectors=g.sectors;
#endif
    struct blockdev disk={sectors,rd,&fd,writing?wr:0,writing?flush:0,rd_many,writing?wr_many:0};struct volume v={&disk,0,sectors};struct ffs_report r={0};int ok;
    if(formatting){time_t now=time(0);ok=ffs_format_progress(&v,format,now>0?(uint64_t)now:0,(uint32_t)now,progress);
        if(ok&&!defer_check){puts("Checking new filesystem");fflush(stdout);ok=ffs_check(&v,0,&r);}
        if(ok&&defer_check)puts("Filesystem created; full check deferred until installation is complete");}
    else ok=ffs_check(&v,writing,&r);
    if(ok&&!defer_check)printf("ffs%u: %llu fragments, %llu inodes, %llu directories, %llu files\n",r.format,(unsigned long long)r.fragments,(unsigned long long)r.inodes,(unsigned long long)r.dirs,(unsigned long long)r.files);
    else if(!ok)fprintf(stderr,"%s: unsupported geometry, corruption or io error (%llu accounting errors)\n",cmd,(unsigned long long)r.errors);
    if(close(fd)<0)ok=0;
    return ok?0:1;
}
