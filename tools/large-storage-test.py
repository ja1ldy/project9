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
  if(op==DC_INFO){ *(struct diskinfo*)buf=(struct diskinfo){capacity,DC_START,count,DC_READY|DC_AUTHORIZED,DC_AHCI,0}; return 0; }
  if(op==DC_SEED){ for(int i=0;i<32;i++) ((unsigned char*)buf)[i]=i+1; return 0; }
  if(op==DC_FLUSH_PART) return fsync(fd);
  if((op!=DC_READ_PART && op!=DC_WRITE_PART && op!=DC_FORMAT_WRITE) || n<1 || n>128 || (unsigned)start>=count || (unsigned)n>count-(unsigned)start) return -1;
  off_t pos=((uint64_t)DC_START+(unsigned)start)*512;
  return (op==DC_READ_PART?pread(fd,buf,n*512,pos):pwrite(fd,buf,n*512,pos))==n*512?0:-1;
}
''')
    for name in ('newfs','fsck'):
        subprocess.run(CC+['-O2','-Wall','-Wextra','-Werror','-D_GNU_SOURCE','-I'+str(work),'-idirafter',str(ROOT/'include'),str(ROOT/'usr/bin'/f'{name}.c'),str(work/'adapter.c'),'-o',str(work/name)],check=True)
    # independent verification is optional on hosts with e2fsprogs development headers
    independent=work/'independent'
    probe=subprocess.run(CC+['-O2',str(ROOT/'tools/ext2-independent-test.c'),'-lext2fs','-o',str(independent)],capture_output=True)
    if probe.returncode:
        print('independent ext2 library not available; native checks only',flush=True)
    def run(name, *args, code=0):
        p=subprocess.run([work/name,*args,'sd0p1'],env=dict(os.environ,P9_TEST_IMAGE=str(image)),capture_output=True,text=True)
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
print('large ext2 formatting and offline checks passed')
