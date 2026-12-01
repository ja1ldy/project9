/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#ifndef P9_KLOG_H
#define P9_KLOG_H

#define KLOG_SIZE 8192U
#define KLOG_EMERG 0
#define KLOG_ALERT 1
#define KLOG_CRIT 2
#define KLOG_ERR 3
#define KLOG_WARNING 4
#define KLOG_NOTICE 5
#define KLOG_INFO 6
#define KLOG_DEBUG 7

struct klog {
  char data[KLOG_SIZE];
  unsigned int head, used, dropped;
  int line;
};
void klogput(struct klog *, int, int, unsigned int);
unsigned int klogspan(const struct klog *, unsigned int, const char **);
#endif
