/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include <stdint.h>
#include <stdio.h>
#include <unistd.h>
#include <cpuid.h>
#include "jitterentropy.h"
#include "project9/random.h"

extern int randomctl(int, void *, int);

int main(void)
{
    unsigned int a,b,c,d;
    char seed[RANDOM_SEED_BYTES];
    const unsigned int flags=JENT_DISABLE_INTERNAL_TIMER;
    const unsigned int osr=JENT_MIN_OSR;
    struct rand_data *ec;
    int rc;
    if (getuid()!=0) return 1;
    if (randomctl(RANDOM_STATUS,0,0)==1) return 0;
    if (!__get_cpuid(1,&a,&b,&c,&d) || !(d&(1U<<4)) || (c&(1U<<31))) {
        fprintf(stderr,"jitterseed: no eligible physical timestamp counter\n");
        return 1;
    }
    rc=jent_entropy_init_ex(osr,flags);
    if (rc) {
        fprintf(stderr,"jitterseed: startup health test failed (%d)\n",rc);
        return 1;
    }
    ec=jent_entropy_collector_alloc(osr,flags);
    if (!ec) { fprintf(stderr,"jitterseed: collector unavailable\n"); return 1; }
    rc=jent_read_entropy(ec,seed,sizeof seed);
    jent_entropy_collector_free(ec);
    if (rc==(int)sizeof seed) rc=randomctl(RANDOM_FRESH_SEED,seed,sizeof seed);
    else rc=-1;
    for (volatile char *p=seed;p<seed+sizeof seed;p++) *p=0;
    if (rc) { fprintf(stderr,"jitterseed: collection or kernel seed rejected\n"); return 1; }
    puts("random: software jitter seed accepted");
    return 0;
}
