/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "diskuser.h"
#include "p9newfs.h"

#define BLOCK P9F_BLOCK
#define BATCH 16U
static uchar block[BLOCK], zeros[BATCH*BLOCK], super[BLOCK];

static int
writeblocks(int id, uint n, uint count, void *data)
{
  uchar *p = data;
  while(count){
    uint k = count>BATCH ? BATCH : count;
    if(diskctl(DC_FORMAT_WRITE, id, n*P9F_SPB, k*P9F_SPB, p)<0) return -1;
    n += k; count -= k; p += k*BLOCK;
  }
  return 0;
}

static int
writeblock(int id, uint n)
{
  return writeblocks(id,n,1,block);
}

static void
entry(uint off, uint number, uint room, const char *name, uchar kind)
{
  dput(block+off, number, 4);
  dput(block+off+4, room, 2);
  block[off+6] = strlen(name);
  block[off+7] = kind;
  memmove(block+off+8, name, block[off+6]);
}

static void
inode(uint number, uint mode, uint links, uint size, uint first)
{
  uchar *p = block + ((number-1)%32)*128;
  dput(p, mode, 2);
  dput(p+4, size, 4);
  dput(p+26, links, 2);
  dput(p+28, 8, 4);
  dput(p+40, first, 4);
}

/* set a prefix and the padding beyond the end of a group */
static void
bitmap(uint used, uint valid)
{
  memset(block,0,BLOCK);
  for(uint i=0;i<used;i++) block[i/8] |= 1U<<(i%8);
  for(uint i=valid;i<BLOCK*8;i++) block[i/8] |= 1U<<(i%8);
}

int
main(int argc, char **argv)
{
  struct diskinfo disk;
  int id;
  uint blocks, groups, gdt, totalfree=0, rootdata=0;
  uchar seed[32], *table, *sb=super+1024;

  if(argc != 2 || (id = diskid(argv[1], 1)) < 0){
    printf(2, "usage: newfs partition\n");
    return 2;
  }
  if(diskctl(DC_INFO,id,0,1,&disk)<0 || !(disk.flags & DC_AUTHORIZED) ||
     disk.first!=DC_START || disk.count<DC_MIN || disk.count!=p9f_partition(disk.count) ||
     diskctl(DC_SEED,id,0,1,seed)<0) goto bad;
  blocks=(disk.count-P9J_RESERVED)/P9F_SPB;
  groups=p9f_groups(blocks);
  gdt=p9f_gdt(groups);
  table=malloc(gdt*BLOCK);
  if(!table) goto bad;
  memset(table,0,gdt*BLOCK);
  for(uint g=0;g<groups;g++){
    uint base=g*P9F_BPG, span=blocks-base;
    if(span>P9F_BPG) span=P9F_BPG;
    uint map=base+(p9f_backup(g)?1+gdt:0), data=map+2+P9F_ITABLE;
    uint used=data-base+(g==0?3:0);
    if(used>=span) goto bad;
    uchar *d=table+g*P9F_GD;
    dput(d,map,4); dput(d+4,map+1,4); dput(d+8,map+2,4);
    dput(d+12,span-used,2); dput(d+14,P9F_IPG-(g==0?12:0),2);
    dput(d+16,g==0?2:0,2);
    totalfree+=span-used;
    if(!g) rootdata=data;
  }
  /* invalidate the old superblock before creating new metadata */
  if(writeblock(id,0)<0 || diskctl(DC_FLUSH_PART,id,0,1,block)<0) goto bad;
  p9j_header(block,disk.count-P9J_RESERVED,0);
  if(diskctl(DC_FORMAT_WRITE,id,disk.count-P9J_RESERVED,1,block)<0) goto bad;

  dput(sb,groups*P9F_IPG,4); dput(sb+4,blocks,4);
  dput(sb+12,totalfree,4); dput(sb+16,groups*P9F_IPG-12,4);
  dput(sb+24,2,4); dput(sb+28,2,4);
  dput(sb+32,P9F_BPG,4); dput(sb+36,P9F_BPG,4); dput(sb+40,P9F_IPG,4);
  dput(sb+54,0xffff,2); dput(sb+56,0xef53,2); dput(sb+58,1,2); dput(sb+60,1,2);
  dput(sb+76,1,4); dput(sb+84,11,4); dput(sb+88,128,2);
  dput(sb+96,2,4); dput(sb+100,1,4);
  memmove(sb+104,seed+16,16);
  sb[110]=(sb[110]&15)|0x40; sb[112]=(sb[112]&63)|0x80;

  for(uint g=0;g<groups;g++){
    uint base=g*P9F_BPG, span=blocks-base;
    if(span>P9F_BPG) span=P9F_BPG;
    uint map=dget(table+g*P9F_GD,4), used=p9f_metadata(g,groups)+(g==0?3:0);
    if(p9f_backup(g)){
      if(writeblocks(id,base+1,gdt,table)<0) goto bad;
      if(g){
        memset(block,0,BLOCK);
        memmove(block,sb,1024);
        dput(block+90,g,2);
        if(writeblock(id,base)<0) goto bad;
      }
    }
    bitmap(used,span);
    if(writeblock(id,map)<0) goto bad;
    bitmap(g==0?12:0,P9F_IPG);
    if(writeblock(id,map+1)<0) goto bad;
    for(uint n=0;n<P9F_ITABLE;n+=BATCH){
      uint k=P9F_ITABLE-n>BATCH?BATCH:P9F_ITABLE-n;
      if(writeblocks(id,map+2+n,k,zeros)<0) goto bad;
    }
    if((g+1)%128==0 || g+1==groups)
      printf(1,"newfs: initialized %u/%u block groups\n",g+1,groups);
  }
  memset(block,0,BLOCK);
  inode(2,0040755,3,BLOCK,rootdata);
  inode(11,0040755,2,BLOCK,rootdata+1);
  inode(12,0100000,1,512,rootdata+2);
  if(writeblock(id,rootdata-P9F_ITABLE)<0) goto bad;
  memset(block,0,BLOCK);
  entry(0,2,12,".",2); entry(12,2,12,"..",2); entry(24,11,BLOCK-24,"etc",2);
  if(writeblock(id,rootdata)<0) goto bad;
  memset(block,0,BLOCK);
  entry(0,11,12,".",2); entry(12,2,12,"..",2); entry(24,12,BLOCK-24,"shadow",1);
  if(writeblock(id,rootdata+1)<0) goto bad;
  memset(block,0,BLOCK);
  memmove(block,seed,sizeof(seed));
  if(writeblock(id,rootdata+2)<0) goto bad;
  /* publish the primary clean superblock last */
  if(diskctl(DC_FLUSH_PART,id,0,1,block)<0 ||
     writeblocks(id,0,1,super)<0 || diskctl(DC_FLUSH_PART,id,0,1,block)<0) goto bad;
  free(table);
  printf(1,"newfs: ext2, %u blocks of %u bytes, %u groups, native undo journal\n",blocks,BLOCK,groups);
  return 0;
bad:
  printf(2,"newfs: cannot format the selected authorized partition\n");
  return 1;
}
