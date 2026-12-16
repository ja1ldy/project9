/* SPDX-License-Identifier: ISC */
#ifndef P9_STORAGE_H
#define P9_STORAGE_H
#include <stdint.h>
#include <stddef.h>
#define BLOCK_BULK_SECTORS 128u
struct blockdev {
    uint64_t sectors;
    int (*read)(void *,uint64_t,uint8_t *);
    void *arg;
    int (*write)(void *,uint64_t,const uint8_t *);
    int (*flush)(void *);
    int (*read_many)(void *,uint64_t,unsigned,uint8_t *);
    int (*write_many)(void *,uint64_t,unsigned,const uint8_t *);
};
struct volume { const struct blockdev *dev; uint64_t first,count; };
uint16_t disk16(const uint8_t *);
uint32_t disk32(const uint8_t *);
uint64_t disk64(const uint8_t *);
int volume_read(const struct volume *,uint64_t,void *,size_t);
int volume_write(const struct volume *,uint64_t,const void *,size_t);
int volume_flush(const struct volume *);
void block_reset(void);
int mbr_volume(const struct blockdev *,unsigned,struct volume *,unsigned *);
unsigned gpt_partitions(const struct blockdev *,struct volume *,unsigned);
unsigned bsd_partitions(const struct volume *,struct volume *,unsigned);
#define FS_UFS1 1u
#define FS_EXT2 2u
#define FS_UFS2 3u
#define UFS_WRITE_MAX_FRAGS UINT64_C(1048576)
#define UFS_WRITE_MAX_INODES UINT64_C(1048576)
#define FS_REG 0100000u
#define FS_DIR 0040000u
#define FS_LNK 0120000u
#define FS_TYPE 0170000u
struct filesystem {
    struct volume vol;
    unsigned type,writable,metadata,allocation,full_paths;
    uint32_t block,frag,frags,groups,ipg,fpg,iblk,cgo,mask,root;
    uint32_t inode_size,first_data;
    uint64_t blocks,super_offset;
};
struct fsnode {uint64_t size;uint32_t mode,ino;uint64_t ptr[15],blocks; uint32_t uid,gid,nlink; int64_t atime,mtime,ctime; uint32_t ansec,mnsec,cnsec;};
struct fsdent {uint32_t ino;char name[256];};
int ufs_mount(struct filesystem *,const struct volume *);
struct ufs_space {uint64_t free_blocks,free_frags,free_inodes;uint64_t first_block;uint32_t first_inode;};
int ufs_alloc_ready(const struct filesystem *);
int ufs_alloc_path(const char *);
int ufs_write_path(const struct filesystem *,const char *);
int ufs_create(struct filesystem *,const char *,unsigned,struct fsnode *);
int ufs_chmod_tree(struct filesystem *,const char *,unsigned);
int ufs_fchmod_tree(struct filesystem *,uint32_t,unsigned);
int ufs_mkdir_tree(struct filesystem *,const char *,unsigned);
int ufs_symlink_tree(struct filesystem *,const char *,const char *);
int ufs_remove_tree(struct filesystem *,const char *,int);
int ufs_move_tree(struct filesystem *,const char *,const char *);
int ufs_create_tree(struct filesystem *,const char *,unsigned,struct fsnode *);
int ufs_resize_tree(struct filesystem *,struct fsnode *,uint64_t);
int ufs_write_alloc(struct filesystem *,struct fsnode *,uint64_t,const void *,size_t);
int ufs_small_resize(struct filesystem *,struct fsnode *,uint64_t);
int ufs_mkdir(struct filesystem *,const char *,unsigned);
int ufs_rmdir(struct filesystem *,const char *);
int ufs_move(struct filesystem *,const char *,const char *);
int ufs_remove(struct filesystem *,const char *);
int ufs_audit(const struct filesystem *,struct ufs_space *);
int ufs_inode_offset(const struct filesystem *,uint32_t,uint64_t *);
int ufs_tmp_path(const char *);
int ufs_chmod(const struct filesystem *,const char *,unsigned);
int ufs_rename(const struct filesystem *,const char *,const char *);
int ufs_resize(const struct filesystem *,struct fsnode *,uint64_t);
int ufs_append(const struct filesystem *,struct fsnode *,const void *,size_t);
int ufs_inode(const struct filesystem *,uint32_t,struct fsnode *);
int ext2_mount(struct filesystem *,const struct volume *);
int ext2_inode(const struct filesystem *,uint32_t,struct fsnode *);
int fs_mount(struct filesystem *,const struct volume *);
int fs_inode(const struct filesystem *,uint32_t,struct fsnode *);
int fs_read(const struct filesystem *,const struct fsnode *,uint64_t,void *,size_t);
int fs_write(const struct filesystem *,const struct fsnode *,uint64_t,const void *,size_t);
int fs_next(const struct filesystem *,const struct fsnode *,uint64_t *,struct fsdent *);
int fs_readlink(const struct filesystem *,const struct fsnode *,char *,size_t);
int fs_resolve(const struct filesystem *,const char *,struct fsnode *,int);
int fs_lookup(const struct filesystem *,const char *,struct fsnode *);
struct pmm;
void storage_probe(struct pmm *,unsigned,unsigned);
int storage_disk_installing(const struct blockdev *);
int storage_raw_writable(const struct volume *);
extern struct filesystem rootfs;
#endif
