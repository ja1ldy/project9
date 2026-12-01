/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include <assert.h>
#include <stdio.h>
#include "../include/re_ring.h"
int main(void){
  for(unsigned i=0;i<16;i++){
    assert(re_rx_owned(i,16,2048)==(RE_OWN|2048|(i==15?RE_EOR:0)));
    for(unsigned n=14;n<=1514;n++){
      unsigned int v=re_tx_owned(i,16,n);
      assert((v&0xffff)==(n<60?60:n));
      assert((v&(RE_OWN|RE_SOF|RE_EOF))==(RE_OWN|RE_SOF|RE_EOF));
      assert(!!(v&RE_EOR)==(i==15));
      unsigned s=RE_SOF|RE_EOF|(n+4);
      assert(re_rx_length(s,0)==(int)n);
      assert(re_rx_length(s|RE_OWN,0)==-1);
      assert(re_rx_length(s|0x00200000,0)==-1);
      assert(re_rx_length(s,1)==-1);
    }
  }
  for(unsigned n=0;n<0x4000;n++){
    unsigned s=RE_SOF|RE_EOF|n;
    assert(re_rx_length(s,0)==(n>=18&&n<=1518?(int)n-4:-1));
    assert(re_rx_length(s&~RE_SOF,0)==-1);
    assert(re_rx_length(s&~RE_EOF,0)==-1);
  }
  puts("realtek descriptor lengths ownership and error rejection passed");
  return 0;
}
