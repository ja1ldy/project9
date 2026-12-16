/* SPDX-License-Identifier: ISC */
#include "ffs_tools.h"
#include <string.h>
#define BS 8192u
#define FR 1024u
#define FPB 8u
#define FPG_MAX 32768u
static void p16(uint8_t *p,uint16_t n){p[0]=(uint8_t)n;p[1]=(uint8_t)(n>>8);}
static void p32(uint8_t *p,uint32_t n){p16(p,(uint16_t)n);p16(p+2,(uint16_t)(n>>16));}
static void p64(uint8_t *p,uint64_t n){p32(p,(uint32_t)n);p32(p+4,(uint32_t)(n>>32));}
static unsigned rnd(unsigned n,unsigned a){return ((n+a-1)/a)*a;}
static int write_frag(const struct volume *v,uint64_t f,const void *p,size_t n){return volume_write(v,f*FR,p,n);}
static void dirent(uint8_t *p,unsigned ino,unsigned reclen,const char *name){size_t n=strlen(name);p32(p,ino);p16(p+4,(uint16_t)reclen);p[6]=4;p[7]=(uint8_t)n;memcpy(p+8,name,n);}
/* choose geometry from the real bitmap inode and summary field limits */
int ffs_geometry(uint64_t sectors,unsigned format,struct ffs_geometry *out){
    if(!out||(format!=1&&format!=2)||sectors<4096||sectors>INT64_MAX/512)return 0;
    uint64_t total=(sectors/2)&~UINT64_C(7);
    if(format==1&&total>FFS1_TOOL_MAX_FRAGS)return 0;
    unsigned wide=format==2,inode=wide?256:128,inopb=BS/inode;
    unsigned sblock=wide?64:8,sblk=sblock+8,cblk=sblk+8,iblk=cblk+8,imap=wide?168:176;
    unsigned maxfpg=FPG_MAX;
    if(wide&&total>FFS1_TOOL_MAX_FRAGS)maxfpg=(BS-imap-(2*inopb+7)/8)*8;
    unsigned fpg=maxfpg;
    /* prefer normal inode density before using the largest bitmap geometry */
    unsigned dense=((BS-imap)*8*16/17)&~7u;
    if(wide&&total>FFS1_TOOL_MAX_FRAGS&&1+(total-1)/dense<=UINT32_MAX/4096u&&((1+(total-1)/dense)*16+FR-1)/FR<dense/2)fpg=dense;
    if(total<=FFS1_TOOL_MAX_FRAGS){uint64_t n=1+(total-1)/FPG_MAX;fpg=rnd((unsigned)((total+n-1)/n),FPB);}
    for(;fpg>=FPB;fpg-=FPB){
        uint64_t ng=1+(total-1)/fpg;
        if(ng>UINT32_MAX||ng*16>UINT32_MAX)continue;
        unsigned groups=(unsigned)ng,last=(unsigned)(total-(ng-1)*fpg);
        uint64_t csbytes=(ng*16+FR-1)&~(uint64_t)(FR-1);
        if(csbytes>UINT32_MAX||last<=iblk+8||fpg<=iblk+8||csbytes/FR>fpg-iblk-8)continue;
        unsigned ipg=rnd((fpg+15)/16,inopb);
        if(wide){
            unsigned cap=(BS-imap-fpg/8)*8;
            uint64_t byino=UINT32_MAX/ng;
            uint64_t byspace=(uint64_t)(fpg-iblk-8-csbytes/FR)*FR/inode;
            uint64_t bytail=(uint64_t)(last-iblk-8)*FR/inode;
            if(ipg>cap)ipg=cap;
            if(ipg>byino)ipg=(unsigned)byino;
            if(ipg>byspace)ipg=(unsigned)byspace;
            if(ipg>bytail)ipg=(unsigned)bytail;
            ipg-=ipg%inopb;
            if(ipg<2*inopb)continue;
        }
        unsigned dblk=iblk+ipg*inode/FR,cssize=(unsigned)csbytes;
        unsigned bmap=imap+(ipg+7)/8,end=bmap+(fpg+7)/8,cgsize=rnd(end,FR);
        if((uint64_t)groups*ipg>UINT32_MAX||cgsize>BS||last<dblk+8||fpg<dblk+cssize/FR+8||total<dblk+cssize/FR+8)continue;
        *out=(struct ffs_geometry){total,groups,fpg,ipg,last,cssize,cgsize,sblk,cblk,iblk,dblk,imap,bmap,end};
        return 1;
    }
    return 0;
}
int ffs_format_progress(const struct volume *v,unsigned format,uint64_t now,uint32_t serial,void (*progress)(unsigned,unsigned)){
    struct ffs_geometry geo;
    if(!v||!v->dev||!v->dev->write||!v->dev->flush||v->first>v->dev->sectors||v->count>v->dev->sectors-v->first||!ffs_geometry(v->count,format,&geo))return 0;
    unsigned wide=format==2,inode=wide?256:128,inopb=BS/inode,nindir=BS/(wide?8:4);
    uint64_t total=geo.total;
    unsigned groups=geo.groups,fpg=geo.fpg,ipg=geo.ipg,last=geo.last,cssize=geo.cssize,csfrags=cssize/FR;
    unsigned sblock=wide?64:8,sblk=geo.sblk,cblk=geo.cblk,iblk=geo.iblk,dblk=geo.dblk,imap=geo.imap,bmap=geo.bmap,end=geo.end,cgsize=geo.cgsize;
    static uint8_t sb[BS],cg[BS],data[BS],summary[BS],wide_group[4*BS];
    memset(sb,0,sizeof(sb));memset(data,0,sizeof(data));memset(summary,0,sizeof(summary));
    /* write invalid primary superblocks before replacing the metadata */
    if(!write_frag(v,8,data,BS)||!write_frag(v,64,data,BS)||!volume_flush(v))return 0;
    p32(sb+8,sblk);p32(sb+12,cblk);p32(sb+16,iblk);p32(sb+20,dblk);p32(sb+28,UINT32_MAX);
    p32(sb+32,(uint32_t)now);p32(sb+36,total<=INT32_MAX?(uint32_t)total:0);p32(sb+44,groups);p32(sb+48,BS);p32(sb+52,FR);p32(sb+56,FPB);
    p32(sb+60,5);p32(sb+68,60);p32(sb+72,~(BS-1));p32(sb+76,~(FR-1));p32(sb+80,13);p32(sb+84,10);
    p32(sb+88,1);p32(sb+92,fpg/FPB);p32(sb+96,3);p32(sb+100,1);p32(sb+104,2048);p32(sb+116,nindir);p32(sb+120,inopb);p32(sb+124,2);
    p32(sb+132,fpg*2);p32(sb+136,1);p32(sb+144,(uint32_t)now);p32(sb+148,serial);
    p32(sb+152,dblk);p32(sb+156,cssize);p32(sb+160,cgsize);p32(sb+164,1);p32(sb+168,fpg*2);p32(sb+172,fpg*2);p32(sb+176,groups);p32(sb+180,1);p32(sb+184,ipg);p32(sb+188,fpg);
    sb[209]=1;sb[211]=128;
    p64(sb+1000,(uint64_t)sblock*FR);p64(sb+1072,now);p64(sb+1080,total);p64(sb+1096,dblk);
    p32(sb+1196,16384);p32(sb+1200,64);p32(sb+1320,wide?120:60);p32(sb+1324,2);
    uint64_t max=12ull*BS,span=BS;for(unsigned i=0;i<3;++i){span*=nindir;max+=span;}p64(sb+1328,max-1);p64(sb+1336,BS-1);p64(sb+1344,FR-1);p32(sb+1356,1);p32(sb+1360,1);
    unsigned root=dblk+csfrags;
    // derive final free counts before writing any cylinder group
    uint64_t totals[4]={1,0,(uint64_t)groups*ipg-3,0};
    uint64_t dsize=total-(uint64_t)groups*dblk+(uint64_t)(groups-1)*sblk-csfrags;
    unsigned first=root+1,rounded=rnd(first,FPB);
    totals[1]=(total-(uint64_t)rounded-(uint64_t)(groups-1)*(dblk-sblk))/FPB;
    totals[3]=rounded-first;
    p32(sb+40,dsize<=INT32_MAX?(uint32_t)dsize:0);p64(sb+1088,dsize);
    for(unsigned i=0;i<4;++i){p32(sb+192+4*i,totals[i]<=INT32_MAX?(uint32_t)totals[i]:0);p64(sb+1008+8*i,totals[i]);}
    p32(sb+1372,wide?0x19540119:0x11954);
    uint64_t observed[4]={0};
    unsigned last_percent=0;
    if(progress)progress(0,groups);
    for(unsigned g=0;g<groups;++g){
        unsigned count=g+1==groups?last:fpg,first=g?dblk:root+1;
        uint64_t base=(uint64_t)g*fpg;memset(cg,0,sizeof(cg));
        p32(cg+4,0x90255);p32(cg+12,g);p32(cg+20,count);p32(cg+92,imap);p32(cg+96,bmap);p32(cg+100,end);
        unsigned initialized=wide?(ipg<2*inopb?ipg:2*inopb):ipg;
        if(wide){p32(cg+116,ipg);p32(cg+120,initialized);p64(cg+136,now);}else{p32(cg+8,(uint32_t)now);p16(cg+16,g+1==groups?0:1);p16(cg+18,(uint16_t)ipg);p32(cg+84,168);p32(cg+88,172);}
        unsigned cs[4]={g?0:1,0,ipg-(g?0:3),0},runs[8]={0};
        if(!g)cg[imap]=7;
        /* only the space before backup metadata in later groups is free */
        memset(cg+bmap,255,count/8);
        if(g)memset(cg+bmap+sblk/8,0,(dblk-sblk)/8);
        else{
            memset(cg+bmap,0,first/8);
            if(first%8)cg[bmap+first/8]=(uint8_t)(255u<<(first%8));
        }
        for(unsigned i=0;i<count/8;++i){unsigned b=cg[bmap+i];if(b==255){++cs[1];continue;}
            for(unsigned j=0;j<8;){if(!(b&(1u<<j))){++j;continue;}unsigned n=0;while(j<8&&(b&(1u<<j))){++n;++j;}++runs[n];cs[3]+=n;}}
        for(unsigned i=1;i<8;++i)p32(cg+52+i*4,runs[i]);
        if(!wide){p32(cg+168,cs[1]);p16(cg+172,(uint16_t)cs[1]);}
        for(unsigned i=0;i<4;++i){p32(cg+24+4*i,cs[i]);p32(summary+(16*g)%BS+4*i,cs[i]);observed[i]+=cs[i];}
        /* stream cylinder summaries without a disk sized buffer */
        if((16*(g+1))%BS==0||g+1==groups){
            unsigned at=(16*g)/BS*BS,n=cssize-at;
            if(n>BS)n=BS;
            if(!write_frag(v,dblk+at/FR,summary,n))return 0;
            memset(summary,0,sizeof(summary));
        }
        // write contiguous backup superblock and group metadata in one io
        if(wide){
            memset(wide_group,0,sizeof(wide_group));
            memcpy(wide_group,sb,BS);memcpy(wide_group+BS,cg,BS);
        }else if(!write_frag(v,base+cblk,cg,sizeof(cg)))return 0;
        memset(data,0,sizeof(data));
        for(unsigned i=0;i<initialized;i+=inopb){
            if(!g&&!i){uint8_t *r=data+2*inode;p16(r,FS_DIR|0755);p16(r+2,2);
                if(wide){p64(r+16,512);p64(r+24,2);p64(r+32,now);p64(r+40,now);p64(r+48,now);p64(r+56,now);p64(r+112,root);}
                else{p64(r+8,512);p32(r+16,(uint32_t)now);p32(r+24,(uint32_t)now);p32(r+32,(uint32_t)now);p32(r+40,root);p32(r+104,2);}}
            if(wide)memcpy(wide_group+2*BS+(size_t)i*inode,data,BS);
            else if(!write_frag(v,base+iblk+(uint64_t)i*inode/FR,data,sizeof(data)))return 0;
            memset(data,0,sizeof(data));
        }
        if(wide&&!write_frag(v,base+sblk,wide_group,2*BS+(size_t)initialized*inode))return 0;
        unsigned percent=(unsigned)((uint64_t)(g+1)*100/groups);
        if(progress&&(percent>=last_percent+5||g+1==groups)){progress(g+1,groups);last_percent=percent;}
    }
    for(unsigned i=0;i<4;++i)if(observed[i]!=totals[i])return 0;
    memset(data,0,sizeof(data));dirent(data,2,12,".");dirent(data+12,2,500,"..");
    if(!write_frag(v,root,data,FR))return 0;
    /* publish backups and finally the primary superblock */
    if(!wide)for(unsigned g=0;g<groups;++g)if(!write_frag(v,(uint64_t)g*fpg+sblk,sb,sizeof(sb)))return 0;
    return volume_flush(v)&&write_frag(v,sblock,sb,sizeof(sb))&&volume_flush(v);
}

int ffs_format(const struct volume *v,unsigned format,uint64_t now,uint32_t serial){return ffs_format_progress(v,format,now,serial,0);}
