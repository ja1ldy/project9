/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../include/p9pf.h"
#include "../usr/bin/pfparse.h"
#define CHECK(x) do { if(!(x)){fprintf(stderr,"pf parser test failed: %s\n",#x);abort();} } while(0)
int
main(void)
{
  struct pf_config config, before;
  unsigned int line;
  const char *good="# default\npass in tcp 65535\nblock out any\npass out udp 53 # dns\npass in icmp\r\n";
  CHECK(!pfparse(good,strlen(good),&config,&line));
  CHECK(config.enabled==1 && config.version==PF_VERSION && config.count==4);
  CHECK(config.rules[0].port==65535 && config.rules[1].action==PF_BLOCK && config.rules[2].port==53);
  before=config;
  const char *bad[]={"pass in","pass up tcp","deny in tcp","pass in ip","pass in tcp 0","pass in tcp 65536","pass in tcp -1","pass in udp 9999999999999999999","pass in any 53","pass in icmp 1","pass in udp 53 extra"};
  for(unsigned int i=0;i<sizeof bad/sizeof bad[0];i++){
    CHECK(pfparse(bad[i],strlen(bad[i]),&config,&line)<0);
    CHECK(!memcmp(&config,&before,sizeof config));
  }
  char text[PF_FILE_MAX+1];
  memset(text,' ',sizeof text);
  CHECK(pfparse(text,sizeof text,&config,&line)<0);
  CHECK(pfparse("pass in tcp\0",12,&config,&line)<0);
  text[0]=0;
  for(int i=0;i<PF_MAX_RULES;i++)strcat(text,"pass in tcp\n");
  CHECK(!pfparse(text,strlen(text),&config,&line) && config.count==PF_MAX_RULES);
  strcat(text,"pass in tcp\n");
  CHECK(pfparse(text,strlen(text),&config,&line)<0 && line==PF_MAX_RULES+1);
  CHECK(!pfparse("# default\n",10,&config,&line) && !config.count && config.enabled);
  puts("firewall configuration parser bounds and atomic error handling passed");
  return 0;
}
