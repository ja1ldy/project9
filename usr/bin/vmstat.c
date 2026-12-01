/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "diskuser.h"
#include "param.h"
#include "procinfo.h"
#include "p9abi.h"

static struct procinfo procs[NPROC];

static uint
rate(uint value, uint old, uint elapsed)
{
  return (value-old)/elapsed;
}

int
main(int argc, char **argv)
{
  uint interval=0, count=1, last=0;
  struct diskstats old={0}, now;
  if(argc>3 || (argc>=2 && (parseuint(argv[1], &interval)<0 || !interval || interval>0x7fffffffU/P9_HZ)) ||
     (argc==3 && (parseuint(argv[2], &count)<0 || !count))){
    printf(2,"usage: vmstat [interval [count]]\n");
    return 2;
  }
  printf(1,"r  s  usedK  freeK  read/s  write/s  rsect/s  wsect/s  flush/s  err/s\n");
  for(uint i=0; argc==2 || i<count; i++){
    int n=getprocs(procs,NPROC), r=0, s=0;
    int avail=freemem(), total=memlimit();
    uint time=(uint)uptime()/P9_HZ, elapsed=time-last;
    if(!elapsed) elapsed=1;
    if(n<0 || n>NPROC || avail<0 || total<avail || diskctl(DC_STATS,0,0,1,&now)<0){
      printf(2,"vmstat: cannot read system counters\n");
      return 1;
    }
    for(int j=0;j<n;j++){
      r+=procs[j].state=='R';
      s+=procs[j].state=='S';
    }
    printf(1,"%d  %d  %d  %d  %u  %u  %u  %u  %u  %u\n",r,s,(total-avail)/1024,avail/1024,
           rate(now.reads,old.reads,elapsed),rate(now.writes,old.writes,elapsed),
           rate(now.read_sectors,old.read_sectors,elapsed),rate(now.written_sectors,old.written_sectors,elapsed),
           rate(now.flushes,old.flushes,elapsed),rate(now.errors,old.errors,elapsed));
    old=now;
    last=time;
    if(argc!=2 && i+1>=count) break;
    if(sleep(interval*P9_HZ)<0) return 1;
  }
  return 0;
}
