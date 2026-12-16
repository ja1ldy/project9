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
#include "install_target.h"
#include "install_hostname.h"
#include "install_gpt.h"
#include "ffs_tools.h"
#include <sys/wait.h>
#include <errno.h>
#include <sys/mount.h>
static const char *const disks[]={"wd0","wd1","sd0","sd1","sd2","sd3"};
#define IMAGE_PATH "/sets/rootfs.img.gz"
#define IMAGE_CHUNK 65536u
static int line(char *buf,unsigned n){if(!fgets(buf,n,stdin))return 0;size_t len=strlen(buf);if(!len||buf[len-1]!='\n'){int c;while((c=getchar())!='\n'&&c!=EOF){}return 0;}buf[len-1]=0;return 1;}
static int disk_path(const char *name,char *path){for(unsigned i=0;i<sizeof(disks)/sizeof(disks[0]);++i)if(!strcmp(name,disks[i])){snprintf(path,32,"/dev/%s",name);return 1;}return 0;}
static int io(int fd,uint64_t off,void *p,size_t n,int writing){if(off>INT64_MAX||lseek(fd,(off_t)off,SEEK_SET)!=(off_t)off)return 0;uint8_t *b=p;
    while(n){ssize_t r=writing?write(fd,b,n):read(fd,b,n);if(r<=0||(size_t)r>n)return 0;b+=r;n-=r;}return 1;}
static int target_read(void *arg,uint64_t sector,uint8_t *b){return io(*(int *)arg,sector*512,b,512,0);}
static void p32(uint8_t *p,uint32_t n){for(unsigned i=0;i<4;++i)p[i]=(uint8_t)(n>>(i*8));}
static int checked_write(int fd,uint64_t off,const void *data,size_t n){uint8_t b[512];const uint8_t *p=data;while(n){size_t len=n>sizeof(b)?sizeof(b):n;if(!io(fd,off,(void *)p,len,1)||!io(fd,off,b,len,0)||memcmp(b,p,len))return 0;n-=len;off+=len;p+=len;}return 1;}
static int response(char *name){char buf[64];int fd=open("/install.conf",O_RDONLY);if(fd<0)return 0;ssize_t n=read(fd,buf,sizeof(buf)-1);close(fd);if(n!=23)return 0;buf[n]=0;if(memcmp(buf,"disk=",5)||strcmp(buf+8,"\nconfirm=ERASE\n"))return 0;memcpy(name,buf+5,3);name[3]=0;return 1;}
static int available(const char *path,struct p9_disk_geometry *g){int fd=open(path,O_RDONLY);if(fd<0)return 0;int ok=ioctl(fd,P9_DIOCGINFO,g)==0&&g->sector_size==512&&!g->mounted;close(fd);return ok;}
static uint8_t *load(const char *path,size_t max,size_t *size){struct stat st;if(lstat(path,&st)<0||!S_ISREG(st.st_mode)||!st.st_size||st.st_size>max)return 0;int fd=open(path,O_RDONLY);if(fd<0)return 0;
    uint8_t *data=malloc((size_t)st.st_size);int ok=data&&io(fd,0,data,(size_t)st.st_size,0);close(fd);if(!ok){free(data);return 0;}*size=(size_t)st.st_size;return data;}
struct copy_state {int fd,verify;uint64_t bytes;uint8_t *readback;unsigned percent;};
static int copy_chunk(void *arg,uint64_t off,const uint8_t *data,size_t n){
    struct copy_state *s=arg;uint64_t pos=ROOT_START*512+off;
    if(s->verify){if(!io(s->fd,pos,s->readback,n,0)||memcmp(s->readback,data,n))return 0;}
    else if(!io(s->fd,pos,(void *)data,n,1))return 0;
    unsigned percent=(unsigned)((off+n)*100/s->bytes);
    if(percent>=s->percent+5 || percent==100){printf("  %u%% (%llu/%llu MiB)\n",percent,(unsigned long long)((off+n)/1048576),(unsigned long long)(s->bytes/1048576));fflush(stdout);s->percent=percent;}
    return 1;
}
static int image_size(uint64_t *size){
    size_t n;uint8_t *meta=load("/sets/rootfs.size",8,&n);if(!meta)return 0;
    uint64_t bytes=0;if(n==8)for(unsigned i=0;i<8;++i)bytes|=(uint64_t)meta[i]<<(i*8);free(meta);
    if(bytes<32ull*1048576 || bytes>MAX_ROOT_SECTORS*512 || bytes%1048576)return 0;
    struct stat st;if(lstat(IMAGE_PATH,&st)<0||!S_ISREG(st.st_mode)||st.st_size<18)return 0;
    *size=bytes;return 1;
}
static int write_hostname(const char *hostname){
    char text[256],check[256];
    int n=snprintf(text,sizeof(text),"%s\n",hostname);
    if(n<1||(size_t)n>=sizeof(text))return 0;
    int fd=open("/mnt/etc/hostname",O_WRONLY|O_TRUNC),ok=0;
    if(fd>=0){ok=io(fd,0,text,(size_t)n,1)&&fsync(fd)==0;if(close(fd)<0)ok=0;}
    if(ok){fd=open("/mnt/etc/hostname",O_RDONLY);if(fd<0)ok=0;
        else{struct stat st;ok=fstat(fd,&st)==0&&st.st_size==(uint64_t)n&&io(fd,0,check,(size_t)n,0)&&!memcmp(text,check,(size_t)n);if(close(fd)<0)ok=0;}}
    return ok;
}
static int configure_hostname(const char *disk,const char *hostname,int gpt){
    char part[32];snprintf(part,sizeof(part),"/dev/%s%s1",disk,gpt?"g":"p");
    if(p9_mount(part,"/mnt",1)<0){perror("mount target");return 0;}
    int ok=write_hostname(hostname);
    if(p9_umount("/mnt")<0){perror("unmount target");ok=0;}
    return ok;
}
static int run_tool(const char *path,char *const args[]){
    char *env[]={"PATH=/bin:/sbin", "HOME=/root", "TERM=vt100",0};
    pid_t pid=fork();if(pid<0)return 0;
    if(!pid){execve(path,args,env);_exit(127);}
    int status;pid_t done;do{done=waitpid(pid,&status,0);}while(done<0&&errno==EINTR);
    return done==pid&&status==0;
}
static int install_full(const char *disk,int gpt,const char *hostname){
    char part[32];snprintf(part,sizeof(part),"/dev/%s%s1",disk,gpt?"g":"p");
    char *format[]={"newfs","-O","2","-I","-y",part,0},*check[]={"fsck_ffs","-n",part,0};
    puts("Formatting full target filesystem");fflush(stdout);
    if(!run_tool("/sbin/newfs",format))return 0;
    if(p9_mount(part,"/mnt",1)<0){perror("mount target");return 0;}
    puts("Extracting base system into full FFS2 filesystem");fflush(stdout);
    int ok=extract_install_set("/sets/rootfs.tgz","/mnt");
    if(ok&&strcmp(hostname,INSTALL_HOSTNAME))ok=write_hostname(hostname);
    if(p9_umount("/mnt")<0){perror("unmount target");ok=0;}
    if(!ok)return 0;
    puts("Checking full target filesystem");fflush(stdout);
    return run_tool("/sbin/fsck_ffs",check);
}
static int write_gpt(int fd,uint64_t sectors,uint64_t count,const uint8_t guid[32]){
    uint8_t *entries=malloc(16384),h[512];if(!entries)return 0;
    gpt_entries(entries,count,guid+16);uint32_t crc=gpt_crc(entries,16384);
    gpt_header(h,sectors,count,1,guid,crc);
    int ok=checked_write(fd,(sectors-33)*512,entries,16384)&&checked_write(fd,(sectors-1)*512,h,512);
    gpt_header(h,sectors,count,0,guid,crc);
    ok=ok&&checked_write(fd,2*512,entries,16384)&&checked_write(fd,512,h,512)&&fsync(fd)==0;
    free(entries);return ok;
}
static int install(int automatic,int full){
    char name[64],path[32],hostname[256]=INSTALL_HOSTNAME;struct p9_disk_geometry g;uint8_t table[512]={0};int fd=-1,ok=0,modified=0;
    uint8_t *boot=0,*kernel=0,*readback=0;size_t boot_size=0,kernel_size=0;uint64_t bytes=0;uint8_t guid[32];int gpt=0;
    puts("Detected installation targets (MiB):");
    for(unsigned i=0;i<sizeof(disks)/sizeof(disks[0]);++i){disk_path(disks[i],path);if(available(path,&g))printf("%s: %llu\n",disks[i],(unsigned long long)(g.sectors/2048));}
    if(automatic){if(!response(name)){puts("Invalid /install.conf. No disks modified.");return 0;}}
    else{printf("Target disk (or return to cancel): ");fflush(stdout);if(!line(name,sizeof(name))||!*name)return 0;}
    if(!disk_path(name,path)||!available(path,&g)){puts("Unknown or mounted disk.");return 0;}
    if(!automatic){printf("Install %s FFS2 system on %s. Existing data may be lost. Use only a spare disk.\nType ERASE to continue: ",full?"full-capacity":"prebuilt",name);fflush(stdout);char confirm[64];if(!line(confirm,sizeof(confirm))||strcmp(confirm,"ERASE")){puts("Cancelled.");return 0;}}
    if(!automatic){
        for(;;){printf("System hostname? [%s] ",INSTALL_HOSTNAME);fflush(stdout);
            if(!line(hostname,sizeof(hostname)))return 0;
            if(!*hostname)strcpy(hostname,INSTALL_HOSTNAME);
            if(hostname_valid(hostname))break;
            puts("Invalid hostname. Use letters numbers dots and hyphens.");}
        puts("This release uses a single root account without password authentication.");
    }
    boot=load("/sets/boot.bin",512,&boot_size);kernel=load("/sets/kernel.bin",512*1024,&kernel_size);
    readback=malloc(IMAGE_CHUNK);
    if(!image_size(&bytes)||!boot||boot_size!=512||boot[510]!=0x55||boot[511]!=0xaa||!target_zero(boot+440,70)||!kernel||!readback){puts("Invalid installation payload.");goto out;}
    fd=open(path,O_RDWR);if(fd<0){perror(path);goto out;}
    if(ioctl(fd,P9_DIOCGINFO,&g)<0){perror("disk geometry");goto out;}
    if(g.sector_size!=512||g.first||!g.writable||g.mounted){puts("Target refused. Requires a writable unmounted whole disk with 512 byte logical sectors.");goto out;}
    int backup_gpt=0;enum target_state state=target_probe(g.sectors,target_read,&fd,&backup_gpt);
    if(state==TARGET_SMALL){puts("Target refused. Disk is smaller than 48 MiB.");goto out;}
    if(state==TARGET_RANGE){puts("Target refused. Disk exceeds supported byte offsets.");goto out;}
    if(state==TARGET_READ_ERROR){puts("Target refused. Cannot read disk metadata sectors.");goto out;}
    if(state==TARGET_MEDIA){puts("Target refused. Project9 installer media cannot be overwritten.");goto out;}
    if(state==TARGET_USED){
        if(automatic){puts("Target refused. Autoinstall requires a blank spare disk.");goto out;}
        char confirm[64],expected[32];snprintf(expected,sizeof(expected),"ERASE %s",name);
        printf("%s contains existing data. All existing partitions will be lost.\nType %s to overwrite this disk: ",name,expected);fflush(stdout);
        if(!line(confirm,sizeof(confirm))||strcmp(confirm,expected)){puts("Cancelled. No disks modified.");close(fd);return 0;}
    }
    if(full){struct stat archive;
        if(lstat("/sets/rootfs.tgz",&archive)<0||!S_ISREG(archive.st_mode)||archive.st_size<18){puts("Full install archive missing.");goto out;}}
    gpt=full&&g.sectors>UINT64_C(0x100000000);
    uint64_t count=full?full_root_sectors(g.sectors,gpt):bytes/512;
    struct ffs_geometry geo;
    if(full&&(!count||!ffs_geometry(count,2,&geo))){puts("Full target exceeds FFS2 geometry limits. No disks modified.");goto out;}
    if(gpt){if(getentropy(guid,sizeof(guid))<0){puts("GPT disk GUID generation unavailable. No disks modified.");goto out;}
        for(unsigned i=0;i<32;i+=16){guid[i+7]=(guid[i+7]&15)|64;guid[i+8]=(guid[i+8]&63)|128;}}
    uint64_t kernel_lba=gpt?GPT_KERNEL_LBA:1;
    if(!full&&count>target_root_sectors(g.sectors)){puts("Target refused. Disk too small for prebuilt root image.");goto out;}
    printf("Target capacity: %llu MiB; FFS2 root: %llu MiB\n",(unsigned long long)(g.sectors/2048),(unsigned long long)(count/2048));
    if(!full&&g.sectors-ROOT_START>count)puts("Remaining disk space will be unused by this version.");
    /* leave an inactive partition and no boot code until the filesystem is verified */
    table[447]=0xfe;table[448]=table[449]=0xff;table[450]=0xa5;table[451]=0xfe;table[452]=table[453]=0xff;
    if(gpt){table[447]=0;table[448]=2;table[449]=0;table[450]=0xee;p32(table+454,1);p32(table+458,UINT32_MAX);}
    else {p32(table+454,(uint32_t)ROOT_START);p32(table+458,(uint32_t)count);}
    table[510]=0x55;table[511]=0xaa;
    modified=1;
    if(!checked_write(fd,0,table,sizeof(table))||fsync(fd)<0)goto out;
    if(state==TARGET_USED){
        uint8_t zero[512]={0};
        if(!checked_write(fd,512,zero,sizeof(zero))||
           (backup_gpt&&!checked_write(fd,(g.sectors-1)*512,zero,sizeof(zero)))||fsync(fd)<0)goto out;
    }
    if(gpt&&!write_gpt(fd,g.sectors,count,guid))goto out;
    if(full){
        if(close(fd)<0){fd=-1;goto out;}fd=-1;
        if(!install_full(name,gpt,hostname))goto out;
        fd=open(path,O_RDWR);if(fd<0)goto out;
        if(ioctl(fd,P9_DIOCGINFO,&g)<0||g.first||g.sector_size!=512||!g.writable||g.mounted||full_root_sectors(g.sectors,gpt)!=count)goto out;
    }else{
    struct copy_state copy={fd,0,bytes,readback,0};
    puts("Writing prebuilt FFS2 image");fflush(stdout);
    if(!stream_image(IMAGE_PATH,bytes,copy_chunk,&copy)||fsync(fd)<0)goto out;
    puts("Verifying FFS2 image");fflush(stdout);copy.verify=1;copy.percent=0;
    if(!stream_image(IMAGE_PATH,bytes,copy_chunk,&copy))goto out;
    }
    uint8_t current[512];if(!io(fd,0,current,sizeof(current),0)||memcmp(current,table,sizeof(table)))goto out;
    /* write the padded kernel window in large aligned transfers */
    uint8_t *window=calloc(1,IMAGE_CHUNK);if(!window)goto out;
    int kernel_ok=1;
    for(size_t off=0;off<512*1024;off+=IMAGE_CHUNK){
        memset(window,0,IMAGE_CHUNK);
        if(off<kernel_size){size_t n=kernel_size-off;if(n>IMAGE_CHUNK)n=IMAGE_CHUNK;memcpy(window,kernel+off,n);}
        if(!io(fd,kernel_lba*512+off,window,IMAGE_CHUNK,1)){kernel_ok=0;break;}
    }
    if(kernel_ok)kernel_ok=fsync(fd)==0;
    for(size_t off=0;kernel_ok&&off<512*1024;off+=IMAGE_CHUNK){
        memset(window,0,IMAGE_CHUNK);
        if(off<kernel_size){size_t n=kernel_size-off;if(n>IMAGE_CHUNK)n=IMAGE_CHUNK;memcpy(window,kernel+off,n);}
        if(!io(fd,kernel_lba*512+off,readback,IMAGE_CHUNK,0)||memcmp(window,readback,IMAGE_CHUNK))kernel_ok=0;
    }
    free(window);if(!kernel_ok)goto out;
    if(fsync(fd)<0)goto out;
    if(!full&&strcmp(hostname,INSTALL_HOSTNAME)){
        puts("Configuring hostname");fflush(stdout);
        if(close(fd)<0){fd=-1;goto out;}fd=-1;
        if(!configure_hostname(name,hostname,gpt))goto out;
        fd=open(path,O_RDWR);if(fd<0)goto out;
        if(ioctl(fd,P9_DIOCGINFO,&g)<0||g.first||g.sector_size!=512||!g.writable||g.mounted||g.sectors<ROOT_START+count||
           !io(fd,0,current,sizeof(current),0)||memcmp(current,table,sizeof(table)))goto out;
    }
    memcpy(table,boot,440);
    if(gpt)memcpy(table+440,"P9GP",4);else table[446]=0x80;
    if(!checked_write(fd,0,table,sizeof(table))||fsync(fd)<0)goto out;
    ok=1;
 out:
    if(fd>=0)close(fd);
    free(boot);free(kernel);free(readback);
    if(ok){
        puts("\nCongratulations! Your Project9 system has been installed successfully.");
        printf("System hostname: %s\n",hostname);
        puts("Installation complete. Remove installer media and reboot.");
        puts("Normal boot enables audited installed root writes. Use boot -s for read-only recovery.");
    }
    else if(modified)puts("Installation failed. Target may be partly written. Do not boot it.");
    else puts("Installation failed. No disks modified.");
    return ok;
}
int main(int argc,char **argv){if(argc>2||(argc==2&&strcmp(argv[1],"-a")&&strcmp(argv[1],"-F"))){fprintf(stderr,"usage: install [-a|-F]\n");return 2;}return install(argc==2&&!strcmp(argv[1],"-a"),argc==2&&!strcmp(argv[1],"-F"))?0:1;}
