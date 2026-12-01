/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "klog.h"

static struct klog log;
static char output[KLOG_SIZE+1];

static unsigned int
snapshot(void)
{
  const char *data;
  unsigned int n, off = 0;

  while((n = klogspan(&log, off, &data)) != 0){
    assert(n <= KLOG_SIZE-off);
    memcpy(output+off, data, n);
    off += n;
  }
  output[off] = 0;
  return off;
}

int
main(void)
{
  assert(snapshot() == 0);
  klogput(&log, 'a', KLOG_INFO, 0);
  klogput(&log, 'b', KLOG_DEBUG, 1);
  klogput(&log, '\n', KLOG_INFO, 2);
  klogput(&log, 27, KLOG_EMERG, ~0U);
  klogput(&log, '\n', KLOG_EMERG, ~0U);
  assert(snapshot() == strlen("[0] <6> ab\n[4294967295] <0> ?\n"));
  assert(!strcmp(output, "[0] <6> ab\n[4294967295] <0> ?\n"));
  for(unsigned i = 0; i < KLOG_SIZE*3; i++)
    klogput(&log, 'a'+i%26, KLOG_NOTICE, 100);
  assert(snapshot() == KLOG_SIZE && log.dropped > 0);
  for(unsigned i = 0; i < KLOG_SIZE; i++)
    assert(output[i] == (char)('a'+(KLOG_SIZE*2+i)%26));
  log.dropped = ~0U;
  klogput(&log, '!', KLOG_ERR, 101);
  assert(snapshot() == KLOG_SIZE && output[KLOG_SIZE-1] == '!' && log.dropped == ~0U);
  puts("kernel log empty snapshot timestamps severity control bytes wraparound and saturation tests passed");
  return 0;
}
