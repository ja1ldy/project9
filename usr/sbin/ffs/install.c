/* SPDX-License-Identifier: ISC */
#include "extract.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/ioctl.h>
#include <sys/mount.h>
#include <sys/wait.h>
#include <errno.h>
#define ROOT_START 32768ull
#define MAX_ROOT_SECTORS (2ull*1048576)
static const char *const disks[]={"wd0","wd1","sd0","sd1","sd2","sd3"};
static const char *const sets[]={"base","etc","man","xbase","xfont","xserv","xshare","kern"};
static int line(char *buf,unsigned n){if(!fgets(buf,n,stdin))return 0;size_t len=strlen(buf);if(!len||buf[len-1]!='\n'){int c;while((c=getchar())!='\n'&&c!=EOF){}return 0;}buf[len-1]=0;return 1;}
static int disk_path(const char *name,char *path){for(unsigned i=0;i<sizeof(disks)/sizeof(disks[0]);++i)if(!strcmp(name,disks[i])){snprintf(path,32,"/dev/%s",name);return 1;}return 0;}
static int io(int fd,uint64_t off,void *p,size_t n,int writing){if(off>INT64_MAX||lseek(fd,(off_t)off,SEEK_SET)!=(off_t)off)return 0;uint8_t *b=p;
    while(n){ssize_t r=writing?write(fd,b,n):read(fd,b,n);if(r<=0||(size_t)r>n)return 0;b+=r;n-=r;}return 1;}
static int allzero(const uint8_t *p,unsigned n){for(unsigned i=0;i<n;++i)if(p[i])return 0;return 1;}
static int blank(int fd,uint64_t sectors){uint8_t b[512];return sectors>=ROOT_START+65536&&sectors<=INT64_MAX/512&&io(fd,0,b,sizeof(b),0)&&allzero(b,sizeof(b))&&io(fd,512,b,sizeof(b),0)&&allzero(b,sizeof(b))&&io(fd,(sectors-1)*512,b,sizeof(b),0)&&allzero(b,sizeof(b));}
static void p32(uint8_t *p,uint32_t n){for(unsigned i=0;i<4;++i)p[i]=(uint8_t)(n>>(i*8));}
static int checked_write(int fd,uint64_t off,const void *data,size_t n){uint8_t b[512];const uint8_t *p=data;while(n){size_t len=n>sizeof(b)?sizeof(b):n;if(!io(fd,off,(void *)p,len,1)||!io(fd,off,b,len,0)||memcmp(b,p,len))return 0;n-=len;off+=len;p+=len;}return 1;}
static int run(char *const argv[]){pid_t p=fork();if(p<0)return 0;if(!p){execve(argv[0],argv,environ);_exit(127);}int st;while(waitpid(p,&st,0)<0)if(errno!=EINTR)return 0;return WIFEXITED(st)&&WEXITSTATUS(st)==0;}
static int response(char *name){char buf[64];int fd=open("/install.conf",O_RDONLY);if(fd<0)return 0;ssize_t n=read(fd,buf,sizeof(buf)-1);close(fd);if(n!=23)return 0;buf[n]=0;if(memcmp(buf,"disk=",5)||strcmp(buf+8,"\nconfirm=ERASE\n"))return 0;memcpy(name,buf+5,3);name[3]=0;return 1;}
static int available(const char *path,struct p9_disk_geometry *g){int fd=open(path,O_RDONLY);if(fd<0)return 0;int ok=ioctl(fd,P9_DIOCGINFO,g)==0&&g->sector_size==512&&!g->mounted;close(fd);return ok;}
static uint8_t *load(const char *path,size_t max,size_t *size){struct stat st;if(lstat(path,&st)<0||!S_ISREG(st.st_mode)||!st.st_size||st.st_size>max)return 0;int fd=open(path,O_RDONLY);if(fd<0)return 0;
    uint8_t *data=malloc((size_t)st.st_size);int ok=data&&io(fd,0,data,(size_t)st.st_size,0);close(fd);if(!ok){free(data);return 0;}*size=(size_t)st.st_size;return data;}
static int marker(void){int fd=open("/mnt/.p9-installed",O_WRONLY|O_CREAT|O_EXCL,0600);if(fd<0)return 0;int ok=write(fd,"ffs2\n",5)==5&&fsync(fd)==0;if(close(fd)<0)ok=0;return ok;}
static int install(int automatic){
    char name[64],path[32],part[40],archive[64];struct p9_disk_geometry g;uint8_t table[512]={0};int fd=-1,mounted=0,ok=0;
    uint8_t *boot=0,*kernel=0;size_t boot_size=0,kernel_size=0;
    puts("Detected installation targets (MiB):");
    for(unsigned i=0;i<sizeof(disks)/sizeof(disks[0]);++i){disk_path(disks[i],path);if(available(path,&g))printf("%s: %llu\n",disks[i],(unsigned long long)(g.sectors/2048));}
    if(automatic){if(!response(name)){puts("Invalid /install.conf. No disks modified.");return 0;}}
    else{printf("Target disk (or return to cancel): ");fflush(stdout);if(!line(name,sizeof(name))||!*name)return 0;}
    if(!disk_path(name,path)||!available(path,&g)){puts("Unknown or mounted disk.");return 0;}
    if(!automatic){printf("Install FFS2 and distribution sets on %s. Existing data may be lost. Use only a spare disk.\nType ERASE to continue: ",name);fflush(stdout);char confirm[64];if(!line(confirm,sizeof(confirm))||strcmp(confirm,"ERASE")){puts("Cancelled.");return 0;}}
    for(unsigned i=0;i<sizeof(sets)/sizeof(sets[0]);++i){struct stat st;snprintf(archive,sizeof(archive),"/sets/%s.tgz",sets[i]);if(lstat(archive,&st)<0||!S_ISREG(st.st_mode)||!st.st_size){puts("Installation sets missing. No disks modified.");return 0;}}
    fd=open(path,O_RDWR);if(fd<0||ioctl(fd,P9_DIOCGINFO,&g)<0||!g.writable||g.mounted||g.first||!blank(fd,g.sectors)){puts("Target refused. Requires an unmounted blank spare disk of at least 48 MiB.");goto out;}
    uint64_t count=g.sectors-ROOT_START;if(count>MAX_ROOT_SECTORS)count=MAX_ROOT_SECTORS;count&=~15ull;
    /* leave an inactive partition and no boot code until the filesystem is verified */
    table[447]=0xfe;table[448]=table[449]=0xff;table[450]=0xa5;table[451]=0xfe;table[452]=table[453]=0xff;
    p32(table+454,(uint32_t)ROOT_START);p32(table+458,(uint32_t)count);table[510]=0x55;table[511]=0xaa;
    if(!checked_write(fd,0,table,sizeof(table))||fsync(fd)<0)goto out;
    if(close(fd)<0){fd=-1;goto out;}fd=-1;
    snprintf(part,sizeof(part),"%sp1",path);
    printf("Formatting FFS2 root (%llu MiB)\n",(unsigned long long)(count/2048));
    char *newfs[]={"/sbin/newfs","-O","2","-y",part,0};if(!run(newfs))goto out;
    if(p9_mount(part,"/mnt",1)<0){perror("mount");goto out;}mounted=1;
    for(unsigned i=0;i<sizeof(sets)/sizeof(sets[0]);++i){snprintf(archive,sizeof(archive),"/sets/%s.tgz",sets[i]);printf("Extracting %s.tgz\n",sets[i]);fflush(stdout);if(!extract_set(archive,"/mnt"))goto out;}
    if(!marker())goto out;
    boot=load("/mnt/usr/mdec/boot.bin",512,&boot_size);kernel=load("/mnt/usr/mdec/kernel.bin",512*1024,&kernel_size);
    if(!boot||boot_size!=512||boot[510]!=0x55||boot[511]!=0xaa||!allzero(boot+440,70)||!kernel)goto out;
    if(p9_umount("/mnt")<0){perror("umount");goto out;}mounted=0;
    char *fsck[]={"/sbin/fsck_ffs","-n",part,0};if(!run(fsck))goto out;
    fd=open(path,O_RDWR);if(fd<0)goto out;
    uint8_t current[512];if(!io(fd,0,current,sizeof(current),0)||memcmp(current,table,sizeof(table)))goto out;
    /* zero the unused tail of the fixed bios kernel transfer window */
    if(!checked_write(fd,512,kernel,kernel_size))goto out;
    uint8_t zeros[512]={0};for(uint64_t off=512+kernel_size;off<512+512*1024;){size_t n=512+512*1024-off;if(n>512)n=512;if(!checked_write(fd,off,zeros,n))goto out;off+=n;}
    if(fsync(fd)<0)goto out;
    memcpy(table,boot,440);table[446]=0x80;
    if(!checked_write(fd,0,table,sizeof(table))||fsync(fd)<0)goto out;
    ok=1;
 out:
    if(mounted&&p9_umount("/mnt")<0)perror("umount");
    if(fd>=0)close(fd);
    free(boot);free(kernel);
    if(ok)puts("Installation complete. Remove installer media and reboot.");
    else puts("Installation failed. Target may be partly written. Do not boot it.");
    return ok;
}
int main(int argc,char **argv){if(argc>2||(argc==2&&strcmp(argv[1],"-a"))){fprintf(stderr,"usage: install [-a]\n");return 2;}return install(argc==2)?0:1;}
