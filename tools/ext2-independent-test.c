/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include <ext2fs/ext2fs.h>
#include <stdio.h>
#include <string.h>
#include <assert.h>

int main(int argc,char **argv)
{
  ext2_filsys fs;
  struct ext2_inode raw;
  ext2_ino_t shadow;
  int write=argc==3;
  assert(argc==2 || write);
  assert(!ext2fs_open2(argv[1],"offset=5242880",EXT2_FLAG_64BITS|(write?EXT2_FLAG_RW:0),0,0,unix_io_manager,&fs));
  assert(fs->blocksize==4096 && !ext2fs_check_desc(fs) && !ext2fs_read_bitmaps(fs));
  assert(!ext2fs_namei(fs,EXT2_ROOT_INO,EXT2_ROOT_INO,"/etc/shadow",&shadow));
  assert(shadow==12 && !ext2fs_read_inode(fs,shadow,&raw));
  assert(raw.i_mode==0100000 && raw.i_size==512 && raw.i_links_count==1);
  if(write){
    assert(fs->group_desc_count>=3);
    ext2_ino_t ino=2*1024+1;
    blk64_t block=ext2fs_inode_table_loc(fs,2)+32;
    assert(!ext2fs_test_inode_bitmap2(fs->inode_map,ino));
    assert(!ext2fs_test_block_bitmap2(fs->block_map,block));
    memset(&raw,0,sizeof(raw));
    raw.i_mode=0100644; raw.i_size=4096; raw.i_links_count=1;
    raw.i_blocks=8; raw.i_block[0]=block;
    ext2fs_inode_alloc_stats2(fs,ino,1,0);
    ext2fs_block_alloc_stats2(fs,block,1);
    assert(!ext2fs_write_new_inode(fs,ino,&raw));
    assert(!ext2fs_link(fs,EXT2_ROOT_INO,"cross-group",ino,EXT2_FT_REG_FILE));
  }
  assert(!ext2fs_close(fs));
  puts(write?"independent ext2 library cross group fixture created":"independent ext2 library geometry and root verified");
  return 0;
}
