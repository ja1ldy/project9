/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#ifndef PROJECT9_GM45_GGTT_H
#define PROJECT9_GM45_GGTT_H

#include "gm45.h"

#define GM45_GGTT_OBJECTS 4U
#define GM45_GGTT_MAX_PAGES GM45_NATIVE_PAGES

enum gm45ggttstate {
  GGTT_FREE, GGTT_RESERVED, GGTT_READY, GGTT_BOUND, GGTT_PINNED
};

struct gm45ggttobject {
  uint id, start, count, backing, allocated;
  enum gm45ggttstate state;
  char *pages[GM45_GGTT_MAX_PAGES];
};

/* boot cpu only before the kernel publishes any aperture mappings */
struct gm45ggtt {
  volatile uint *pte;
  uint entries, nextid;
  struct gm45ggttobject objects[GM45_GGTT_OBJECTS];
};

int gm45ggttinit(struct gm45ggtt *, volatile uint *, uint);
uint gm45ggttreserve(struct gm45ggtt *, uint, uint, uint, uint, uint,
                     int (*)(const volatile uint *, uint, uint), const volatile uint *);
const struct gm45ggttobject *gm45ggttget(struct gm45ggtt *, uint);
int gm45ggttalloc(struct gm45ggtt *, uint);
int gm45ggttbind(struct gm45ggtt *, uint);
int gm45ggttpin(struct gm45ggtt *, uint);
int gm45ggttrelease(struct gm45ggtt *, uint);

#endif
