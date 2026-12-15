/* SPDX-License-Identifier: ISC */
#include "devfs.h"
static const struct blockdev *disks[DEV_DISKS];
static const char *const fixed[]={".","..","null","zero","console","tty"};
static int same(const char *a,const char *b) {while(*a && *a==*b){++a;++b;}return *a==*b;}
void devfs_register_disk(unsigned index,const struct blockdev *disk) {
    if(index<DEV_DISKS)disks[index]=disk;
}
static unsigned disk_id(unsigned index,unsigned part,unsigned raw){return DEV_DISK_BASE+2*(index*DEV_PARTS+part)+raw;}
int devfs_volume(unsigned kind,struct volume *v) {
    if(kind<DEV_DISK_BASE)return 0;
    unsigned id=(kind-DEV_DISK_BASE)/2,index=id/DEV_PARTS,part=id%DEV_PARTS;
    if(index>=DEV_DISKS || !disks[index])return 0;
    const struct blockdev *d=disks[index];
    if(!d->sectors || d->sectors>INT64_MAX/512)return 0;
    if(!part){*v=(struct volume){d,0,d->sectors};return 1;}
    if(part<=4){unsigned type;return mbr_volume(d,part-1,v,&type) && type!=0xee;}
    struct volume parts[128];unsigned n=gpt_partitions(d,parts,128);
    if(part-5>=n)return 0;
    *v=parts[part-5];return 1;
}
static void name_disk(char *name,unsigned index,unsigned part,unsigned raw) {
    unsigned n=0;if(raw)name[n++]='r';name[n++]=index<2?'w':'s';name[n++]='d';name[n++]='0'+(index<2?index:index-2);
    if(part){name[n++]=part<=4?'p':'g';unsigned v=part<=4?part:part-4;if(v>=100)name[n++]='0'+v/100;if(v>=10)name[n++]='0'+v/10%10;name[n++]='0'+v%10;}
    name[n]=0;
}
unsigned devfs_lookup(const char *path) {
    if(same(path,"/dev"))return DEV_DIR;
    const char *prefix="/dev/";while(*prefix)if(*path++!=*prefix++)return DEV_NONE;
    for(unsigned i=2;i<6;++i)if(same(path,fixed[i]))return i;
    unsigned raw=*path=='r';path+=raw;unsigned index;
    if(path[0]=='w' && path[1]=='d' && (path[2]=='0'||path[2]=='1'))index=path[2]-'0';
    else if(path[0]=='s' && path[1]=='d' && path[2]>='0' && path[2]<='3')index=2+path[2]-'0';
    else return DEV_NONE;
    path+=3;unsigned part=0;
    if(*path){unsigned g=*path=='g';if(!g && *path!='p')return DEV_NONE;++path;
        if(*path<'1'||*path>'9')return DEV_NONE;
        while(*path>='0' && *path<='9'){part=10*part+*path++-'0';if(part>128)return DEV_NONE;}
        if(*path || (!g && part>4))return DEV_NONE;
        if(g)part+=4;
    }
    unsigned id=disk_id(index,part,raw);struct volume v;
    return devfs_volume(id,&v)?id:DEV_NONE;
}
int devfs_next(uint64_t *offset,struct fsdent *dent) {
    if(*offset<6){const char *name=fixed[*offset];*dent=(struct fsdent){.ino=(uint32_t)(*offset+1)};
        for(unsigned i=0;(dent->name[i]=name[i]);++i){}++*offset;return 1;}
    /* skip absent disks and empty partition ranges */
    while(*offset<6+2*DEV_DISKS*DEV_PARTS){unsigned pos=(unsigned)(*offset-6),index=pos/(2*DEV_PARTS),part=pos/2%DEV_PARTS,raw=pos%2;
        if(!disks[index]){*offset=6+2*(index+1)*DEV_PARTS;continue;}
        unsigned id=disk_id(index,part,raw);struct volume v;
        ++*offset;
        if(!devfs_volume(id,&v)){if(part>=5){*offset=6+2*(index+1)*DEV_PARTS;}continue;}
        *dent=(struct fsdent){.ino=id};name_disk(dent->name,index,part,raw);return 1;
    }
    return 0;
}
