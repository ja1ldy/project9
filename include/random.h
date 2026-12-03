/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#ifndef P9_RANDOM_H
#define P9_RANDOM_H
#define RANDOM_GET 0
#define RANDOM_SEED 1
#define RANDOM_STATUS 2
#define RANDOM_HARDWARE 3
#define RANDOM_VOLATILE 4
#define RANDOM_FRESH_SEED 5
#define RANDOM_EVENT_IRQ 1
#define RANDOM_EVENT_DISK 2
#define RANDOM_EVENT_NET 3
#define RANDOM_MAX 256
#define RANDOM_SEED_BYTES 32
#ifdef P9_RANDOM_KERNEL
void randominit(void);
void randomseedtrusted(const unsigned char [32]);
void randomevent(unsigned int, unsigned int);
int randombytes(void *, int);
int randomready(void);
#endif
#endif
