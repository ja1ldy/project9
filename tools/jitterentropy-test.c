/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include <stdio.h>
#include <string.h>
#include "jitterentropy.h"
#include "arch/jitterentropy-arch-timer.h"
static void fixed(void *arg,uint64_t *out){(void)arg;*out=100;}
int main(int argc,char **argv)
{
    unsigned int flags=JENT_DISABLE_INTERNAL_TIMER,osr=JENT_MIN_OSR;
    char a[32],b[32];
    if(argc==2 && !strcmp(argv[1],"fixed")){
        if(jent_set_mock_timer(fixed,0))return 1;
        if(!jent_entropy_init_ex(osr,flags)){puts("fixed clock was accepted");return 1;}
        puts("jitterentropy rejected fixed clock");return 0;
    }
    int rc=jent_entropy_init_ex(osr,flags);
    if(rc){printf("host clock rejected by jitterentropy (%d)\n",rc);return 77;}
    struct rand_data *ec=jent_entropy_collector_alloc(osr,flags);
    if(!ec)return 1;
    int ok=jent_read_entropy(ec,a,sizeof a)==sizeof a && jent_read_entropy(ec,b,sizeof b)==sizeof b && memcmp(a,b,sizeof a);
    jent_entropy_collector_free(ec);
    memset(a,0,sizeof a);memset(b,0,sizeof b);
    puts(ok?"jitterentropy host collection passed":"jitterentropy host collection failed");
    return !ok;
}
