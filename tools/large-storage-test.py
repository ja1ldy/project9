# Project9 contributions are under ISC. See LICENSE for scope and upstream terms.
import os
from pathlib import Path
import shlex
import shutil
import struct
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parent.parent
CC = shlex.split(os.environ.get('HOSTCC', 'cc'))

# use the actual native utilities against a sparse regular file
with tempfile.TemporaryDirectory(prefix='p9-large-storage-') as tmp:
    work = Path(tmp)
    shutil.copyfile(ROOT / "include/diskuser.h", work / "diskuser.h")
    (work/'types.h').write_text('typedef unsigned int uint; typedef unsigned char uchar; typedef unsigned short ushort;\n')
    (work/'user.h').write_text('''#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#define printf dprintf
''')
    (work/'adapter.c').write_text('''#define _FILE_OFFSET_BITS 64
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include "diskctl.h"
#include "p9newfs.h"
int diskctl(int op,int id,int start,int n,void *buf) {
  static int fd=-1;
  struct stat st;
  if(id!=4) return -1;
  if(fd<0) fd=open(getenv("P9_TEST_IMAGE"),O_RDWR|O_NOFOLLOW);
  if(fd<0 || fstat(fd,&st)<0 || !S_ISREG(st.st_mode)) return -1;
  unsigned int capacity=st.st_size/512, count=p9f_partition(capacity-DC_START-1);
  if(getenv("P9_TEST_COUNT")) count=strtoul(getenv("P9_TEST_COUNT"),0,10);
  if(op==DC_INFO){ *(struct diskinfo*)buf=(struct diskinfo){capacity,DC_START,count,DC_READY|DC_AUTHORIZED,DC_AHCI,0}; return 0; }
  if(op==DC_SEED){ for(int i=0;i<32;i++) ((unsigned char*)buf)[i]=i+1; return 0; }
  if(op==DC_FLUSH_PART) return fsync(fd);
  if((op!=DC_READ_PART && op!=DC_WRITE_PART && op!=DC_FORMAT_WRITE) || n<1 || n>128 || (unsigned)start>=count || (unsigned)n>count-(unsigned)start) return -1;
  off_t pos=((uint64_t)DC_START+(unsigned)start)*512;
  return (op==DC_READ_PART?pread(fd,buf,n*512,pos):pwrite(fd,buf,n*512,pos))==n*512?0:-1;
}
''')
    for name in ('newfs','fsck','mkfs.rfs','fsck.rfs'):
        subprocess.run(CC+['-O2','-Wall','-Wextra','-Werror','-D_GNU_SOURCE','-I'+str(work),'-idirafter',str(ROOT/'include'),str(ROOT/'usr/bin'/f'{name}.c'),str(work/'adapter.c'),'-o',str(work/name)],check=True)
    import sys
    sys.path.insert(0,str(ROOT/'tools'))
    from rockfs import validate, seal, sector_scan, crc_sectors, BACKUP, BLOCKCRC
    from p9journal import header, RESERVED
    from rfsmeta import scan
    # independent verification is optional on hosts with e2fsprogs development headers
    independent=work/'independent'
    probe=subprocess.run(CC+['-O2',str(ROOT/'tools/ext2-independent-test.c'),'-lext2fs','-o',str(independent)],capture_output=True)
    if probe.returncode:
        print('independent ext2 library not available; native checks only',flush=True)
    def run(name, *args, code=0, count=None):
        env=dict(os.environ,P9_TEST_IMAGE=str(image))
        if count is not None: env['P9_TEST_COUNT']=str(count)
        p=subprocess.run([work/name,*args,'sd0p1'],env=env,capture_output=True,text=True)
        assert p.returncode==code,(name,p.returncode,p.stdout,p.stderr)
        return p.stdout
    def edit(at,data):
        with image.open('r+b') as f:
            f.seek(at); f.write(data)
    def read(at,n):
        with image.open('rb') as f:
            f.seek(at); return f.read(n)
    base=10240*512
    for sectors in (81920, 3*262144+10240+8192+100, 625142448):
        image=work/'disk.img'
        with image.open('wb') as f: f.truncate(sectors*512)
        print(run('newfs').strip().splitlines()[-1],flush=True)
        sb=read(base+1024,1024)
        blocks=struct.unpack_from('<I',sb,4)[0]
        groups=(blocks+32767)//32768
        count=blocks*8+8192
        assert count<=sectors-10240-1 and sectors-10240-count<4096
        assert read(base+blocks*4096,4)==b'P9J1'
        assert groups==(blocks+32767)//32768 and groups*1024==struct.unpack_from('<I',sb,0)[0]
        print(run('fsck').strip().splitlines()[-1],flush=True)
        if independent.exists():
            subprocess.run([independent,image],check=True)
            if groups==3:
                subprocess.run([independent,image,'write'],check=True)
                assert '4 inodes' in run('fsck')
        if sectors==625142448:
            assert groups>2000 and blocks*4096>319_000_000_000
            # corrupt a bitmap in the last group and require repair to find it
            gd=read(base+4096+(groups-1)*32,32)
            bmap=struct.unpack_from('<I',gd,0)[0]
            at=base+bmap*4096+100
            original=read(at,1)
            edit(at,bytes([original[0]^1]))
            run('fsck',code=1)
            assert 'repaired' in run('fsck','-y')
            assert read(at,1)==original
            run('fsck')
        image.unlink()
    for sectors in (81920, 3*262144+10240+8192+100):
        image=work/'rfs.img'
        with image.open('wb') as f: f.truncate(sectors*512)
        print(run('mkfs.rfs').strip().splitlines()[-1],flush=True)
        sb=read(base+1024,512)
        blocks=struct.unpack_from('<I',sb,4)[0]
        capacity=image.stat().st_size//512
        oldblocks=(capacity-10240-1-RESERVED)//8
        oldgroups=(oldblocks-1)//32768+1
        last=oldgroups-1
        def power(n, b):
            while n>1 and n%b==0: n//=b
            return n==1
        overhead=34+(1+(oldgroups*32+4095)//4096 if last<2 or any(power(last,b) for b in (3,5,7)) else 0)+(3 if not last else 0)
        if oldblocks-last*32768<=overhead: oldblocks=last*32768
        limit=oldblocks*8
        validate(sb,limit)
        assert struct.unpack_from('<II',sb,500)==(2,3)
        assert read(base+(limit+RESERVED-1)*512,512)==sb
        with image.open('rb') as f:
            groups=scan(f,base,sb)
            sector_scan(f,base//512,blocks*8)
        print(run('fsck.rfs').strip().splitlines()[-1],flush=True)
        run('fsck',code=2)
        run('fsck.rfs','-y',code=2)
        gd=read(base+4096,32)
        bmap,imap,table=struct.unpack_from('<III',gd)
        for pos in (base+1024+508,base+(limit+RESERVED-1)*512+508,base+4096+28,base+bmap*4096+4,
                    base+imap*4096+2,base+table*4096+128+4,base+(table+32)*4096+9,base+blocks*8*512+5):
            old=read(pos,1)
            edit(pos,bytes([old[0]^1]))
            p=subprocess.run([work/'fsck.rfs','sd0p1'],env=dict(os.environ,P9_TEST_IMAGE=str(image)),capture_output=True)
            assert p.returncode!=0,(pos,p.stdout,p.stderr)
            edit(pos,old)
        run('fsck.rfs')
        image.unlink()
    # create independent small geometries with 256 byte inodes and no dirent type field
    for bsize in (1024,2048):
        image=work/'small-rfs.img'
        first=int(bsize==1024)
        blocks=64; ipg=32; ibytes=256; bpg=bsize*8
        bmap=first+2; imap=bmap+1; table=imap+1
        data=table+(ipg*ibytes+bsize-1)//bsize
        used=data+2-first
        free=blocks-first-used
        fs=bytearray(blocks*bsize)
        sb=memoryview(fs)[1024:1536]
        log=bsize.bit_length()-11
        struct.pack_into('<11I',sb,0,ipg,blocks,0,free,21,first,log,log,bpg,bpg,ipg)
        struct.pack_into('<HH',sb,56,0xef53,1)
        struct.pack_into('<II',sb,72,0,1)
        struct.pack_into('<IH',sb,84,11,ibytes)
        struct.pack_into('<IIIHHH',fs,(first+1)*bsize,bmap,imap,table,free,21,1)
        valid=blocks-first
        fs[bmap*bsize:(bmap+1)*bsize]=((1<<used)-1|(((1<<(bpg-valid))-1)<<valid)).to_bytes(bsize,'little')
        fs[imap*bsize:(imap+1)*bsize]=((1<<11)-1|(((1<<(bpg-ipg))-1)<<ipg)).to_bytes(bsize,'little')
        for ino,mode,size,links,ptr in ((2,0o40755,bsize,2,data),(11,0o100644,6,1,data+1)):
            off=table*bsize+(ino-1)*ibytes
            struct.pack_into('<H',fs,off,mode)
            struct.pack_into('<I',fs,off+4,size)
            struct.pack_into('<HII',fs,off+26,links,bsize//512,0)
            struct.pack_into('<I',fs,off+40,ptr)
        for off,ino,room,name in ((0,2,12,b'.'),(12,2,12,b'..'),(24,11,bsize-24,b'data')):
            at=data*bsize+off
            struct.pack_into('<IHH',fs,at,ino,room,len(name))
            fs[at+8:at+8+len(name)]=name
        fs[(data+1)*bsize:(data+1)*bsize+6]=b'hello\n'
        limit=len(fs)//512
        count=limit+RESERVED
        with image.open('wb') as f:
            f.truncate(base+count*512+512)
            f.seek(base); f.write(fs)
            f.write(header(limit))
            f.seek(base+1024); f.write(seal(sb,1))
        print(run('fsck.rfs',count=count).strip().splitlines()[-1],flush=True)
        with image.open('r+b') as f:
            scan(f,base,sb,'seal')
            f.seek(base+1024); f.write(seal(sb,2))
        print(run('fsck.rfs',count=count).strip().splitlines()[-1],flush=True)
        home=limit
        limit+=crc_sectors(home)
        count=limit+RESERVED
        primary=seal(sb,2,BACKUP|BLOCKCRC)
        with image.open('r+b') as f:
            f.truncate(base+count*512+512)
            f.seek(base+1024); f.write(primary)
            sector_scan(f,base//512,home,'seal')
            f.seek(base+limit*512); f.write(header(limit))
            f.seek(base+(count-1)*512); f.write(primary)
        print(run('fsck.rfs',count=count).strip().splitlines()[-1],flush=True)
        pos=base+(data+1)*bsize
        old=read(pos,1); edit(pos,b'X')
        run('fsck.rfs',count=count,code=1)
        edit(pos,old)
        image.unlink()
print('large ext2 and native RockFS formatting and offline checks passed')
