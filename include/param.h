/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#define NPROC       128  // maximum number of live and unreaped processes
#define NPROC_UID    64  // default per user process limit
#define NPROC_RESERVE 8  // slots reserved for root
#define USTACKPAGES 16   // user stack pages above the guard page
#define KSTACKSIZE 4096  // size of per process kernel stack
#define NCPU          8  // maximum number of cpus
#define NOFILE       64  // descriptor ceiling matches the select ABI
#define FD_INLINE     8  // descriptors stored in each process
#define NFILE       512  // open files per system
#define NLOCAL      256  // local socket structures
#define NINODE       256  // legacy on disk inode limit
#define NINODE_ACTIVE 1024 // maximum referenced in memory inodes
#define NDEV         11  // maximum major device number
#define ROOTDEV       1  // device number of file system root disk
#define MAXENV       32  // max exec environment variables
#define MAXARG       32  // max exec arguments

