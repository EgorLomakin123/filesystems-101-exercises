#pragma once
#include <linux/types.h>
#include <stddef.h>

struct ext2_fs;
struct ext2_blkiter;
struct extent_style_block
{
    __u32 block_count;
    __u32 blkno;
};

/**
   Allocate and initialise the reader of an ext2 file system. An image
   to read is open at file descriptor @fd. @fs takes the ownership of @fd.

   Return values:
   * 0 if successful,
   * a (negative) errno code if an IO or memory allocation error occurred,
   * -EPROTO if the superblock or blockgroup descriptors are corrupted.
 */
int ext2_fs_init(struct ext2_fs **fs, int fd);

/**
   Free resources associated with an ext2 reader @fs.

   Note: ext2_fs_free(NULL) is a no-op.
 */
void ext2_fs_free(struct ext2_fs *fs);

__u32 calculate_block_offset_by_block_number(struct ext2_fs *fs, unsigned int blkno);

size_t ext2_fs_get_block_size(struct ext2_fs *fs);

__u32 ext2_blkiter_get_file_size(struct ext2_blkiter *i);

/**
   Allocate and initialise an iterator over blocks of an inode @ino.
   The inode data is not sparse. The iterator must return block numbers
   in the same order as they would be fetched by a sequential read.

   Hint: you may compare your iterator with results produced by `blocks`
   command of `debugfs`.

   Return values:
   * 0 if successful,
   * a (negative) errno code if an IO or memory allocation error occurred,
   * -EINVAL if the inode number is out range,
   * -ENOENT if the inode number is valid, but the inode is not in use,
   * -EPROTO if the inode has a corrupted block list (e.g. block numbers
             are out of range).
 */
int ext2_blkiter_init(struct ext2_blkiter **i, struct ext2_fs *fs, int ino);

/**
   Advance the iterator, and return the next extent-style block in @extent.

   Return values:
   * +1 if successful and @blkno was updated with a new block number,
   * 0 if successful and the iteration is over,
   * a (negative) errno code if an error occurred.
 */
int ext2_blkiter_next_extent(struct ext2_blkiter *i, struct extent_style_block *extent);

/**
   Free resources associated with an iterator @i.

   Note: ext2_blkiter_free(NULL) is a no-op.
 */
void ext2_blkiter_free(struct ext2_blkiter *i);
