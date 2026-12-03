/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../usr/install/sets.h"

int
main(void)
{
  struct setsize sizes[SET_COUNT];
  FILE *f = tmpfile();
  assert(f);
  fputs("P9SETS3\n",f);
  for(int i=0;i<SET_COUNT;i++) fprintf(f,"%s 1000 10\n",setnames[i]);
  rewind(f);
  assert(!setread(f,sizes));
  fclose(f);
  for(unsigned int m=0;m<=SET_ALL;m++){
    unsigned int mask=setdeps(m);
    assert(mask & SET_BIT(SET_BASE));
    assert(setdeps(mask)==mask);
    for(int i=0;i<SET_COUNT;i++){
      unsigned int toggled=settoggle(mask,i);
      assert(toggled & SET_BIT(SET_BASE));
      assert(setdeps(toggled)==toggled);
      if(!i) assert(toggled==mask);
      else assert(!!(toggled & SET_BIT(i)) != !!(mask & SET_BIT(i)));
    }
  }
  for(int i=0;i<5;i++) assert(setdeps(setprofile(i))==setprofile(i));
  struct setsize min=setbudget(setprofile(0),sizes), all=setbudget(SET_ALL,sizes);
  assert(min.blocks==1256 && min.inodes==42);
  assert(all.blocks==9256 && all.inodes==122);
  for(int rfs=0;rfs<=1;rfs++){
    assert(setfits(32768,rfs,min));
    assert(!setfits(32768,rfs,all));
    assert(setfits(262144,rfs,all));
    assert(!setfits(8192,rfs,min));
    assert(!setfits(32768,rfs,(struct setsize){1,1024}));
  }
  assert(p9f_crcblocks(32768) < 32768/P9F_SPB);
  for(int i=0;i<5;i++){
    f=tmpfile(); assert(f);
    fputs("P9SETS3\n",f);
    for(int j=0;j<SET_COUNT;j++){
      if(i==0 && j==1) fprintf(f,"base 1000 10\n");
      else if(i==1 && j==1) fprintf(f,"%s 4294967296 10\n",setnames[j]);
      else if(i==2 && j==1) fprintf(f,"%s 0 10\n",setnames[j]);
      else if(i==3 && j==1) fprintf(f,"%s 1000 65537\n",setnames[j]);
      else fprintf(f,"%s 1000 10\n",setnames[j]);
    }
    if(i==4) fputs("extra 1 1\n",f);
    rewind(f); assert(setread(f,sizes)<0); fclose(f);
  }
  f=tmpfile(); assert(f);
  fputs("P9SETS2\n",f);
  for(int i=0;i<SET_COUNT;i++) fprintf(f,"%s 1000 10\n",setnames[i]);
  rewind(f); assert(setread(f,sizes)<0); fclose(f);
  puts("installer set dependency closure, size metadata and capacity checks passed");
  return 0;
}
