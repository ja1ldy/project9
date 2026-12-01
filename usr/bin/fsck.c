/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "diskuser.h"
#include "p9newfs.h"
#include "rfs.h"

#ifndef RFS_FORMAT
#define RFS_FORMAT 0
#endif

#define CHUNK 16U

struct node {
  uint refs, parent, dotdot;
  ushort kind, links;
  uchar dot;
};
struct groupcheck {
  struct node *nodes;
  uchar *owners;
  uint map, imap, table, fb, fi, dirs;
};
static struct groupcheck *group;
static uchar super[P9F_BLOCK], bitmap[P9F_BLOCK], expected[P9F_BLOCK], trees[4][P9F_BLOCK];
static uchar inodesbuf[CHUNK*P9F_BLOCK], *descs;
static uint blocks, groups, gdt, ninodes, files, count, freeblocks, freeinodes;
static uint bsize=P9F_BLOCK, spb=P9F_SPB, bpg=P9F_BPG, ipg=P9F_IPG;
static uint itable=P9F_ITABLE, ibytes=128, first, firstino=11, filetype=1, version;
static int disk, errors;
static uchar crcdata[RFS_CRC_ENTRIES*512], crctable[512];

static int
check_sectors(uint home)
{
  for(uint start=0;start<home;){
    uint count=home-start, index=start/RFS_CRC_ENTRIES;
    if(count>RFS_CRC_ENTRIES) count=RFS_CRC_ENTRIES;
    if(diskctl(DC_READ_PART,disk,home+index,1,crctable)<0 ||
       p9j_get(crctable+508)!=rfs_table_crc(crctable,index)){
      printf(2,"fsck.rfs: checksum table sector %u invalid\n",index);
      return -1;
    }
    if(diskctl(DC_READ_PART,disk,start,count,crcdata)<0) return -1;
    for(uint i=0;i<RFS_CRC_ENTRIES;i++){
      uint sector=start+i;
      uint want=i<count && sector!=2?rfs_sector_crc(crcdata+i*512,sector):0;
      if(p9j_get(crctable+4*i)!=want){
        printf(2,"fsck.rfs: sector %u checksum mismatch\n",sector);
        return -1;
      }
    }
    start+=count;
  }
  return 0;
}

static int
io(uint block, uint n, void *buffer, int write)
{
  if(block>=blocks || !n || n>blocks-block || n>CHUNK ||
     diskctl(write?DC_WRITE_PART:DC_READ_PART,disk,block*spb,n*spb,buffer)<0){
    if(!errors++) printf(2,"fsck: disk I/O failed at block %u\n",block);
    return -1;
  }
  return 0;
}

static int
mark(uchar *map, uint bit)
{
  uint mask=1U<<(bit%8);
  int old=map[bit/8]&mask;
  map[bit/8]|=mask;
  return old!=0;
}

static struct node *
node(uint ino)
{
  if(!ino || ino>ninodes || !group[(ino-1)/ipg].nodes) return 0;
  struct node *p=&group[(ino-1)/ipg].nodes[(ino-1)%ipg];
  return p->kind?p:0;
}

static int
own(uint block)
{
  if(block<first || block>=blocks) return -1;
  struct groupcheck *g=&group[(block-first)/bpg];
  if(block<g->table+itable) return -1;
  if(!g->owners){
    g->owners=malloc(bsize);
    if(!g->owners){ printf(2,"fsck: insufficient memory for ownership check\n"); return -1; }
    memset(g->owners,0,bsize);
  }
  return mark(g->owners,(block-first)%bpg)?-1:0;
}

static int
directory(uint n, uchar *buf)
{
  uint len;
  for(uint p=0;p<bsize;p+=len){
    if(bsize-p<8) return -1;
    uint ino=dget(buf+p,4), namelen=buf[p+6], type=buf[p+7];
    len=dget(buf+p+4,2);
    uchar *name=buf+p+8;
    if(len<8 || len%4 || len>bsize-p || namelen>len-8) return -1;
    if(!ino) continue;
    struct node *q=node(ino), *self=node(n);
    if(!namelen || !q || !self) return -1;
    uint kind=q->kind==0040000?2:q->kind==0120000?7:q->kind==0020000?3:q->kind==0140000?6:1;
    if(type && (!filetype || type!=kind)) return -1;
    for(uint i=0;i<namelen;i++) if(!name[i] || name[i]=='/') return -1;
    if(q->refs==~0U) return -1;
    q->refs++;
    if(namelen==1 && name[0]=='.'){
      if(ino!=n || self->dot) return -1;
      self->dot=1;
    } else if(namelen==2 && name[0]=='.' && name[1]=='.'){
      if(self->dotdot || q->kind!=0040000) return -1;
      self->dotdot=ino;
    } else if(q->kind==0040000){
      if(ino==2 || q->parent) return -1;
      q->parent=n;
    }
  }
  return 0;
}

static int
walk(uint ino, uint sector, uint depth, uint logical, uint length)
{
  int dir=node(ino)->kind==0040000;
  if(!sector) return dir && logical<length?-1:0;
  if(logical>=length || own(sector)<0) return -1;
  count++;
  if(!depth)
    return dir && (io(sector,1,trees[0],0)<0 || directory(ino,trees[0])<0)?-1:0;
  if(io(sector,1,trees[depth],0)<0) return -1;
  uint span=1;
  for(uint i=1;i<depth;i++) span*=bsize/4;
  for(uint i=0;i<bsize/4;i++)
    if(walk(ino,dget(trees[depth]+4*i,4),depth-1,logical+i*span,length)<0) return -1;
  return 0;
}

/* first pass records every live inode second pass verifies its data tree */
static int
scan(uint g, int data)
{
  struct groupcheck *s=&group[g];
  if(data && !s->nodes) return 0;
  if(RFS_FORMAT && io(s->imap,1,bitmap,0)<0) return -1;
  for(uint b=0;b<itable;b+=CHUNK){
    uint n=itable-b>CHUNK?CHUNK:itable-b;
    if(io(s->table+b,n,inodesbuf,0)<0) return -1;
    for(uint i=0;i<n*bsize/ibytes;i++){
      uint slot=b*(bsize/ibytes)+i, ino=g*ipg+slot+1;
      if(slot>=ipg) break;
      uchar *p=inodesbuf+i*ibytes;
      uint mode=dget(p,2)&0170000;
      if(RFS_FORMAT && !(bitmap[slot/8]&(1U<<(slot%8)))) continue;
      if(version==RFS_METADATA_VERSION && p9j_get(p+124)!=rfs_metadata_crc(p,124,ino)){
        printf(2,"fsck.rfs: inode %u checksum mismatch\n",ino);
        return -1;
      }
      if(!mode) continue;
      if(!data){
        if((ino<firstino && ino!=2) || dget(p+104,4) || dget(p+108,4) || !dget(p+26,2) ||
           (mode!=0020000 && mode!=0040000 && mode!=0100000 && mode!=0120000 && mode!=0140000)) goto bad;
        if(!s->nodes){
          s->nodes=malloc(ipg*sizeof(struct node));
          if(!s->nodes){ printf(2,"fsck: insufficient memory for inode check\n"); return -1; }
          memset(s->nodes,0,ipg*sizeof(struct node));
        }
        s->nodes[slot].kind=mode;
        s->nodes[slot].links=dget(p+26,2);
        s->dirs+=mode==0040000;
        files++;
        continue;
      }
      uint length=dget(p+4,4);
      count=0;
      if(length>0x7fffffffU || (mode==0040000 && (!length || length%bsize))) goto bad;
      if(mode==0020000 || mode==0140000){
        if(length || dget(p+28,4)) goto bad;
        continue;
      }
      if(mode==0120000 && !dget(p+28,4)){
        if(!length || length>60) goto bad;
        continue;
      }
      length=(length+bsize-1)/bsize;
      for(uint j=0;j<12;j++) if(walk(ino,dget(p+40+4*j,4),0,j,length)<0) goto bad;
      for(uint depth=1,offset=12,span=1;depth<=3;depth++){
        if(walk(ino,dget(p+84+4*depth,4),depth,offset,length)<0) goto bad;
        span*=bsize/4; offset+=span;
      }
      if(dget(p+28,4)!=count*spb) goto bad;
      continue;
    bad:
      printf(2,"fsck: invalid inode or block ownership at inode %u\n",ino);
      return -1;
    }
  }
  return 0;
}

static int
links(void)
{
  struct node *root=node(2);
  if(!root || root->kind!=0040000) return -1;
  root->parent=2;
  for(uint g=0;g<groups;g++){
    if(!group[g].nodes) continue;
    for(uint i=0;i<ipg;i++){
      struct node *p=&group[g].nodes[i];
      if(!p->kind) continue;
      uint ino=g*ipg+i+1;
      if(p->refs!=p->links || (p->kind==0040000 && (!p->parent || p->parent!=p->dotdot || !p->dot))){
        printf(2,"fsck: bad link count or parent for inode %u\n",ino); return -1;
      }
      if(p->kind==0040000){
        uint parent=ino, n=0;
        while(parent!=2 && n++<files){
          struct node *q=node(parent);
          if(!q || q->kind!=0040000) return -1;
          parent=q->parent;
        }
        if(parent!=2){ printf(2,"fsck: disconnected directory\n"); return -1; }
      }
    }
  }
  return 0;
}

static int
comparemap(uint where, int repair)
{
  if(io(where,1,bitmap,0)<0) return -1;
  if(!dcompare(bitmap,expected,bsize)) return 0;
  if(repair && (io(where,1,expected,1)<0 || io(where,1,bitmap,0)<0 || dcompare(bitmap,expected,bsize))) return -1;
  return 1;
}

static int
summaries(int repair)
{
  int mismatch=0;
  freeblocks=freeinodes=0;
  for(uint g=0;g<groups;g++){
    struct groupcheck *s=&group[g];
    uchar *d=descs+g*P9F_GD;
    uint base=first+g*bpg, span=blocks-base;
    if(span>bpg) span=bpg;
    if(s->owners) memmove(expected,s->owners,bsize); else memset(expected,0,bsize);
    for(uint i=0;i<s->table+itable-base;i++) mark(expected,i);
    for(uint i=span;i<bsize*8;i++) mark(expected,i);
    s->fb=0;
    for(uint i=0;i<span;i++) s->fb+=!(expected[i/8]&(1U<<(i%8)));
    int r=comparemap(s->map,repair);
    if(r<0) return -1;
    mismatch|=r;
    memset(expected,0,bsize);
    for(uint i=0;i<ipg;i++) if((g*ipg+i+1<firstino) || (s->nodes && s->nodes[i].kind)) mark(expected,i);
    for(uint i=ipg;i<bsize*8;i++) mark(expected,i);
    s->fi=0;
    for(uint i=0;i<ipg;i++) s->fi+=!(expected[i/8]&(1U<<(i%8)));
    r=comparemap(s->imap,repair);
    if(r<0) return -1;
    mismatch|=r;
    if(dget(d+12,2)!=s->fb || dget(d+14,2)!=s->fi || dget(d+16,2)!=s->dirs) mismatch=1;
    if(repair){ dput(d+12,s->fb,2); dput(d+14,s->fi,2); dput(d+16,s->dirs,2); }
    freeblocks+=s->fb; freeinodes+=s->fi;
  }
  return mismatch;
}

int
main(int argc, char **argv)
{
  struct diskinfo info;
  uchar *sb=super+1024;
  int fix=!RFS_FORMAT && argc==3 && !strcmp(argv[1],"-y");
  int journal=0;
  if((argc!=2 && !fix) || (disk=diskid(argv[argc-1],1))<0){ printf(2,"usage: %s partition\n", RFS_FORMAT ? "fsck.rfs" : "fsck [-y]"); return 2; }
  if(diskctl(DC_INFO,disk,0,1,&info)<0 || info.count<4 || (info.flags&DC_ACTIVE)) goto layout;
  uint usable=info.count;
  if(info.count>P9J_RESERVED){
    uint limit=info.count-P9J_RESERVED;
    if(diskctl(DC_READ_PART,disk,limit,1,bitmap)<0) return 1;
    if(p9j_get(bitmap)==P9J_MAGIC){
      if(!p9j_valid(bitmap,limit) || p9j_get(bitmap+8)){ printf(2,"fsck: invalid or pending native journal\n"); return 1; }
      usable=limit;
      journal=1;
    }
  }
  if(diskctl(DC_READ_PART,disk,2,1,sb)<0) return 1;
  uint sparse=dget(sb+100,4);
  if(RFS_FORMAT){
    if(!journal || !rfs_valid(sb) || dget(sb+58,2)!=1 || dget(sb+24,4)>2) goto layout;
    if(rfs_backup(sb) && (diskctl(DC_READ_PART,disk,info.count-1,1,bitmap)<0 ||
       dcompare(sb,bitmap,512))){
      printf(2,"fsck.rfs: redundant primary mismatch\n");
      return 1;
    }
    version=p9j_get(sb+500);
    uint home=rfs_home(sb,usable);
    if(!home) goto layout;
    if((p9j_get(sb+504)&RFS_BLOCKCRC) && check_sectors(home)<0) return 1;
    usable=home;
    bsize=1024U<<dget(sb+24,4); spb=bsize/512;
    first=dget(sb+20,4); firstino=dget(sb+84,4);
    bpg=dget(sb+32,4); ipg=dget(sb+40,4); ibytes=dget(sb+88,2);
    filetype=!!(dget(sb+96,4)&2);
    if(usable%spb || first!=(bsize==1024) || dget(sb+28,4)!=dget(sb+24,4) ||
       bpg<8 || bpg>bsize*8 || dget(sb+36,4)!=bpg || !ipg || ipg>bsize*8 ||
       ibytes<128 || ibytes>bsize || (ibytes&(ibytes-1)) || firstino<11) goto layout;
    blocks=usable/spb;
    if(blocks<=first || dget(sb+4,4)!=blocks) goto layout;
    groups=(blocks-first-1)/bpg+1;
    if(groups>32768) goto layout;
    ninodes=groups*ipg;
    if(dget(sb,4)!=ninodes || firstino>ninodes) goto layout;
    gdt=(groups*P9F_GD+bsize-1)/bsize;
    itable=(ipg*ibytes+bsize-1)/bsize;
    if(gdt>=blocks-first-1) goto layout;
  } else {
    if(info.count<DC_MIN || usable%spb || rfs_marked(sb)) goto layout;
    blocks=usable/spb;
    if(io(0,1,super,0)<0) return 1;
    groups=p9f_groups(blocks); gdt=p9f_gdt(groups); ninodes=groups*ipg;
    if(dget(sb+56,2)!=0xef53 || dget(sb,4)!=ninodes || dget(sb+4,4)!=blocks || dget(sb+20,4) ||
       dget(sb+24,4)!=2 || dget(sb+28,4)!=2 || dget(sb+32,4)!=P9F_BPG || dget(sb+36,4)!=P9F_BPG ||
       dget(sb+40,4)!=ipg || dget(sb+76,4)!=1 || dget(sb+84,4)!=11 || dget(sb+88,2)!=128 ||
       dget(sb+92,4) || dget(sb+96,4)!=2 || (sparse!=1 && (sparse || groups!=1))) goto layout;
  }
  group=malloc(groups*sizeof(*group)); descs=malloc(gdt*bsize);
  if(!group || !descs){ printf(2,"fsck: insufficient memory for group descriptors\n"); return 1; }
  memset(group,0,groups*sizeof(*group));
  for(uint b=0;b<gdt;){
    uint n=gdt-b>CHUNK?CHUNK:gdt-b;
    if(io(first+1+b,n,descs+b*bsize,0)<0) return 1;
    b+=n;
  }
  for(uint g=0;g<groups;g++){
    uchar *d=descs+g*P9F_GD;
    uint base=first+g*bpg, span=blocks-base;
    if(span>bpg) span=bpg;
    uint start=base+((!(sparse&1) || p9f_backup(g))?1+gdt:0);
    uint map=dget(d,4), imap=dget(d+4,4), table=dget(d+8,4);
    if(RFS_FORMAT){
      if(version==RFS_METADATA_VERSION && p9j_get(d+28)!=rfs_metadata_crc(d,28,g)) goto checksum;
      if(map<start || imap<=map || table<=imap || table>=base+span || itable>base+span-table) goto layout;
      if(version==RFS_METADATA_VERSION &&
         (io(map,1,bitmap,0)<0 || p9j_get(d+20)!=rfs_metadata_crc(bitmap,bsize,g) ||
          io(imap,1,bitmap,0)<0 || p9j_get(d+24)!=rfs_metadata_crc(bitmap,bsize,g))) goto checksum;
    } else if(map!=start || imap!=map+1 || table!=map+2 || table+itable-base>=span) goto layout;
    group[g].map=map; group[g].imap=imap; group[g].table=table;
    continue;
  checksum:
    printf(2,"fsck.rfs: group %u metadata checksum mismatch\n",g);
    return 1;
  }
  for(uint g=0;g<groups;g++){
    if(scan(g,0)<0) return 1;
    if((g+1)%128==0 && groups>128) printf(1,"fsck: scanned %u/%u inode groups\n",g+1,groups);
  }
  for(uint g=0;g<groups;g++) if(scan(g,1)<0) return 1;
  if(links()<0) return 1;
  int mismatch=summaries(0);
  if(mismatch<0) return 1;
  if(mismatch || dget(sb+12,4)!=freeblocks || dget(sb+16,4)!=freeinodes || dget(sb+58,2)!=1){
    if(!fix){ printf(2,"fsck: allocation summary or clean flag differs\n"); return 1; }
    dput(sb+58,0,2);
    if(io(0,1,super,1)<0 || summaries(1)<0) return 1;
    for(uint b=0;b<gdt;b++)
      if(io(1+b,1,descs+b*bsize,1)<0 || io(1+b,1,bitmap,0)<0 || dcompare(bitmap,descs+b*bsize,bsize)) return 1;
    dput(sb+12,freeblocks,4); dput(sb+16,freeinodes,4); dput(sb+58,1,2);
    if(io(0,1,super,1)<0) return 1;
    printf(1,"fsck: repaired allocation metadata\n");
  }
  printf(1,"fsck: %s clean, %u inodes and %u blocks used, %u groups\n",RFS_FORMAT ? (version==2 ? "RockFS v2" : "RockFS v1") : "ext2",files,blocks-freeblocks,groups);
  return 0;
layout:
  printf(2,"fsck: expected an inactive Project9 %s partition\n",RFS_FORMAT ? "RockFS" : "newfs ext2");
  return 2;
}
