#include <ext2_blkiter_extentstyle.h>

#include <stdint.h>
#include <linux/types.h>
#include <linux/byteorder/little_endian.h>
#include <stdbool.h>
#include <fs_malloc.h>
#include <unistd.h>
#include <sys/param.h>

#include <errno.h>

#define BOOT_BLOCK_SIZE 1024
#define SUPERBLOCK_SIZE 1024
#define LOG_SCALE 1024U
#define BITS_PER_BYTE 8
#define DIRECT_BLOCK_NUMBER 12
#define SINGLE_INDIRECT_BLOCK_NUMBER 1
#define DOUBLE_INDIRECT_BLOCK_NUMBER 1
#define TRIPLE_INDIRECT_BLOCK_NUMBER 1
#define BLOCK_GROUP_DESCRIPTOR_SIZE 32
#define FILESYSTEM_IS_CLEAN 1

struct ext2_superblock {
	__le32 inodes_count;
	__le32 blocks_count;
	__le32 not_needed_data1[3];
	__le32 superblock_block;
	__le32 log_block_size;
	__le32 log_fragment_size;
	__le32 blocks_per_group;
	__le32 fragments_per_group;
	__le32 inodes_per_group;
	__le32 not_needed_data2[2];
	__le16 not_needed_data3[3];
	__le16 fs_state;
	__le16 fs_error_handling;
	__le16 not_needed_data4;
	__le32 not_needed_data5[4];
	__le16 not_needed_data6[2];
	__le32 not_needed_data7;
	__le16 inode_size;
};

struct ext2_blockgroup_descriptor {
	__le32 block_bitmap_address;
	__le32 inode_bitmap_address;
	__le32 inode_table_address;
};

struct ext2_inode {
	__le16 mode;
	__le16 uid;
	__le32 size;
	__le32 not_needed_data1[4];
	__le16 not_needed_data2[2];
	__le32 not_needed_data3[3];
	__le32 block_pointers[15];
};

enum ext2_inode_layer {
	IN_INODE_READING = 0,
	LAYER_1 = 1,
	LAYER_2 = 2,
	LAYER_3 = 3
};

struct ext2_indptr_layer {
    __le32* cur_block;
	int cur_block_index;
	bool is_layer_read;
};

// I will store all blockgroup_descriptors in ram, 
// as i calculated it will be near half of kb, so it is not too much
struct ext2_fs {
	int fd;
	struct ext2_superblock sb;
	struct ext2_blockgroup_descriptor *bgds;
	size_t block_size;
};

struct ext2_blkiter {
	struct ext2_fs *fs;
	struct ext2_inode *inode;
	int blocks_to_read;
	int max_pointers_in_block;
	int cur_inode_index;
	enum ext2_inode_layer cur_layer;
	struct ext2_indptr_layer indptr[3];
    int previous_blkno;
    int hole_level;
};

static unsigned long ext2_pow(int base, int exp)
{
    unsigned long result = 1;
    for (int i = 0; i < exp; i++) {
        result *= base;
    }
    return result;
}

// group - 0 based
static __u32 calculate_blockgroup_offset(struct ext2_fs* fs, __u32 group)
{
	__u32 blockgroup_block = __le32_to_cpu(fs->sb.superblock_block) + 1;
	__u32 blockgroup_offset = blockgroup_block * fs->block_size + group * BLOCK_GROUP_DESCRIPTOR_SIZE;
	return blockgroup_offset;
}

static __u32 calculate_block_offset(struct ext2_fs *fs, __u32 block_group, __u32 block_index)
{
    __u32 group_size = __le32_to_cpu(fs->sb.blocks_per_group);
	__u32 block_offset = block_group * fs->block_size * group_size + block_index * fs->block_size;
	return block_offset;
}

size_t ext2_fs_get_block_size(struct ext2_fs *fs)
{
    return fs->block_size;
}

__u32 calculate_block_offset_by_block_number(struct ext2_fs *fs, unsigned int blkno)
{
    __u32 group_size = __le32_to_cpu(fs->sb.blocks_per_group);
    __u32 block_group = blkno / group_size;
    __u32 block_index = blkno % group_size;
    return calculate_block_offset(fs, block_group, block_index);
}

__u32 ext2_blkiter_get_file_size(struct ext2_blkiter *i)
{
    return __le32_to_cpu(i->inode->size);
}

static int ext2_read_superblock(struct ext2_superblock *sb, int fd)
{
	int r = pread(fd, sb, sizeof(struct ext2_superblock), BOOT_BLOCK_SIZE);
	if (r < 0) {
		return -errno;
	}
	if (r != sizeof(struct ext2_superblock)) {
		return -EPROTO;
	}
	if (__le16_to_cpu(sb->fs_state) != FILESYSTEM_IS_CLEAN) {
		return -EPROTO;
	}
	return 0;
}

// group - 0 based
static int ext2_read_blockgroup_descriptor(struct ext2_fs *fs, __u32 group, struct ext2_blockgroup_descriptor *bgd)
{
	__u32 bgd_offset = calculate_blockgroup_offset(fs, group);
	int r = pread(fs->fd, bgd, sizeof(struct ext2_blockgroup_descriptor), bgd_offset);
	if (r < 0) {
		return -errno;
	}
	if (r != sizeof(struct ext2_blockgroup_descriptor)) {
		return -EPROTO;
	}
	return 0;
}

static int ext2_check_inode_in_use(struct ext2_fs *fs, __u32 group, __u32 inode_index_in_group)
{
	uint8_t bitmap[fs->block_size];
    __u32 blocks_per_group = __le32_to_cpu(fs->sb.blocks_per_group);
	__u32 inode_bitmap_block = __le32_to_cpu(fs->bgds[group].inode_bitmap_address);
	__u32 inode_bitmap_block_group = inode_bitmap_block / blocks_per_group;
	__u32 inode_bitmap_block_index = inode_bitmap_block % blocks_per_group;
	__u32 inode_bitmap_offset = calculate_block_offset(fs, inode_bitmap_block_group, inode_bitmap_block_index);
	int r = pread(fs->fd, bitmap, fs->block_size, inode_bitmap_offset);
	if (r < 0) {
		return -errno;
	}
    if (r != (int)fs->block_size) {
        return -EPROTO;
    }
	bool is_in_use = (bitmap[inode_index_in_group / 8] >> (inode_index_in_group % 8)) & 1;
	if (!is_in_use) {
		return -ENOENT;
	}
	return 0;
}

// ino - 1-based
static int ext2_read_inode(struct ext2_fs *fs, int ino, struct ext2_inode *inode)
{
	if (ino < 1) {
		return -EINVAL;
	}
	if ((__u32)ino > __le32_to_cpu(fs->sb.inodes_count)) {
		return -EINVAL;
	}
    __u32 inodes_per_group = __le32_to_cpu(fs->sb.inodes_per_group);
	__u32 actual_ino_index = ino - 1;
	__u32 group = actual_ino_index / inodes_per_group;
	__u32 inode_index_in_group = actual_ino_index % inodes_per_group;
	int r = ext2_check_inode_in_use(fs, group, inode_index_in_group);
	if (r < 0) {
		return r;
	}
	__u32 inode_table_offset = __le32_to_cpu(fs->bgds[group].inode_table_address) * fs->block_size;
	__u16 inode_size = __le16_to_cpu(fs->sb.inode_size);
	__u32 inode_offset = inode_table_offset + inode_index_in_group * inode_size;
	r = pread(fs->fd, inode, sizeof(struct ext2_inode), inode_offset);
	if (r < 0) {
		return -errno;
	}
    if ((__u32)r < sizeof(struct ext2_inode)) {
        return -EPROTO;
    }
	return 0;
}

static int ext2_read_block(struct ext2_fs *fs, __u32 block, void *buf)
{
    __u32 group_size = __le32_to_cpu(fs->sb.blocks_per_group);
	__u32 block_group = block / group_size;
	__u32 block_index = block % group_size;
	if (block >= __le32_to_cpu(fs->sb.blocks_count)) {
		return -EPROTO;
	}
	__u32 block_offset = calculate_block_offset(fs, block_group, block_index);
	int r = pread(fs->fd, buf, fs->block_size, block_offset);
	if (r < 0) {
		return -errno;
	}
	if ((__u32)r != fs->block_size) {
		return -EPROTO;
	}
	return 0;
}

int ext2_fs_init(struct ext2_fs **fs, int fd)
{
	struct ext2_fs* new_fs = fs_xmalloc(sizeof(struct ext2_fs));
	*fs = new_fs;
	new_fs->fd = fd;
	new_fs->bgds = NULL;
	struct ext2_superblock *sb = &new_fs->sb;
	int r = ext2_read_superblock(sb, fd);
	if (r < 0) {
		ext2_fs_free(new_fs);
		return r;
	}
	new_fs->block_size = LOG_SCALE << __le32_to_cpu(sb->log_block_size);
    __u32 blocks_per_group = __le32_to_cpu(sb->blocks_per_group);
    __u32 blocks_count = __le32_to_cpu(sb->blocks_count);
	int amount_of_blockgroups = blocks_count / blocks_per_group;
	if (blocks_count % blocks_per_group != 0) {
		amount_of_blockgroups++;
	}
	struct ext2_blockgroup_descriptor *bgds = fs_xmalloc(sizeof(struct ext2_blockgroup_descriptor) * amount_of_blockgroups);
	new_fs->bgds = bgds;
	for(int i = 0; i < amount_of_blockgroups; i++) {
		r = ext2_read_blockgroup_descriptor(new_fs, i, &bgds[i]);
		if (r < 0) {
			ext2_fs_free(new_fs);
			return r;
		}
	}
	return 0;
}

void ext2_fs_free(struct ext2_fs *fs)
{
	if (fs == NULL) {
		return;
	}
    fs_xfree(fs->bgds);
	close(fs->fd);
	fs_xfree(fs);
}

// files more then 4 gb are not supported (size in bytes must be less then 2^32)
int ext2_blkiter_init(struct ext2_blkiter **i, struct ext2_fs *fs, int ino)
{
	struct ext2_blkiter* new_iter = fs_xmalloc(sizeof(struct ext2_blkiter));
	*i = new_iter;
	new_iter->fs = fs;
    new_iter->max_pointers_in_block = fs->block_size / sizeof(__le32);
	new_iter->cur_inode_index = 0;
	new_iter->cur_layer = IN_INODE_READING;
	for (int i = 0; i < 3; i++) {

		new_iter->indptr[i].cur_block = NULL;
		new_iter->indptr[i].cur_block_index = 0;
		new_iter->indptr[i].is_layer_read = false;
	}
    new_iter->previous_blkno = -1;
	new_iter->inode = fs_xmalloc(sizeof(struct ext2_inode));
	int r = ext2_read_inode(fs, ino, new_iter->inode);
	if (r < 0) {
		ext2_blkiter_free(new_iter);
		return r;
	}
    __u32 inode_size = __le32_to_cpu(new_iter->inode->size);
	new_iter->blocks_to_read = inode_size / fs->block_size;
	if (inode_size % fs->block_size != 0) {
		new_iter->blocks_to_read++;
	}
	return 0;
}

static void ext2_blkiter_switch_layer(struct ext2_blkiter *iter)
{
    struct ext2_indptr_layer *indptr = iter->indptr;
    iter->cur_inode_index++;
    indptr[iter->cur_layer].cur_block = fs_xmalloc(sizeof(__le32) * iter->max_pointers_in_block);
    iter->cur_layer++;
    for (int i = 1; i < (int)iter->cur_layer; i++) {
        indptr[i].is_layer_read = true;
    }
}

// increments the index of the current block in the iterator, and updates the current layer if needed
static void ext2_blkiter_increment_index(struct ext2_blkiter *iter)
{
    struct ext2_indptr_layer *indptr = iter->indptr;
    int skip = MAX(iter->hole_level, 0);
    int start = (int)iter->cur_layer - 1 - skip;

    for (int j = start + 1; j < (int)iter->cur_layer; j++) {
        indptr[j].is_layer_read = true;
    }

    if (start >= 0) {
        indptr[start].cur_block_index++;
        indptr[start].is_layer_read = indptr[start].cur_block_index >= iter->max_pointers_in_block;
        for (int j = start; j > 0 && indptr[j].is_layer_read; j--) {
            indptr[j - 1].cur_block_index++;
            indptr[j - 1].is_layer_read = indptr[j - 1].cur_block_index >= iter->max_pointers_in_block;
        }
    }
    if (start < 0 || indptr[0].is_layer_read)
        ext2_blkiter_switch_layer(iter);
}

// reads the next blocks of the each layer if it is needed, and updates the buffers of the iterator
// returns 1 if successful, 0 if found a hole, or a negative errno code if an error occurred
static int ext2_blkiter_update_buffers(struct ext2_blkiter *iter)
{
    int r = 1;
    struct ext2_indptr_layer *indptr = iter->indptr;
	if (indptr[0].is_layer_read) {
        int blkno_to_read = __le32_to_cpu(iter->inode->block_pointers[iter->cur_inode_index]);
        if (blkno_to_read == 0) {
            iter->hole_level = iter->cur_layer - IN_INODE_READING;
            return 0;
        }
		indptr[0].is_layer_read = false;
		indptr[0].cur_block_index = 0;
		r = ext2_read_block(iter->fs, blkno_to_read, indptr[0].cur_block);
		if (r < 0) {
			return r;
		}
	}
	for (int i = 1; i < LAYER_3; i++) {
		if (indptr[i].is_layer_read) {
            struct ext2_indptr_layer *cur_indptr = &indptr[i - 1];
            int blkno_to_read = __le32_to_cpu(cur_indptr->cur_block[cur_indptr->cur_block_index]);
            if (blkno_to_read == 0) {
                iter->hole_level = iter->cur_layer - i;
                return 0;
            }
			indptr[i].is_layer_read = false;
			indptr[i].cur_block_index = 0;
			r = ext2_read_block(iter->fs, blkno_to_read, indptr[i].cur_block);
			if (r < 0) {
				return r;
			}
		}
	}
    return r;
} 

static int ext2_blkiter_next(struct ext2_blkiter *iter, int *blkno)
{
    iter->hole_level = -1;
    struct ext2_indptr_layer *indptr = iter->indptr;
	if (iter->cur_layer == IN_INODE_READING) {
        __u32 cur_blkno = __le32_to_cpu(iter->inode->block_pointers[iter->cur_inode_index]);
		if (cur_blkno >= __le32_to_cpu(iter->fs->sb.blocks_count)) {
			return -EPROTO;
		}
		*blkno = cur_blkno;
        if (cur_blkno == 0) {
            iter->hole_level = 0;
        }
		iter->cur_inode_index++;
		if (iter->cur_inode_index == DIRECT_BLOCK_NUMBER) {
			indptr[LAYER_1-1].is_layer_read = true;
            indptr[iter->cur_layer].cur_block = fs_xmalloc(sizeof(__le32) * iter->max_pointers_in_block);
			iter->cur_layer++;
		}
		return 1;
	}
	int r;

	r = ext2_blkiter_update_buffers(iter);
    if (r < 0) {
        return r;
    }
    if (r == 0) {
        *blkno = 0;
        ext2_blkiter_increment_index(iter);
        return 1;
    }
    struct ext2_indptr_layer *cur_indptr = &iter->indptr[iter->cur_layer-1];
    __u32 cur_blkno = __le32_to_cpu(cur_indptr->cur_block[cur_indptr->cur_block_index]);
	if (cur_blkno >= __le32_to_cpu(iter->fs->sb.blocks_count)) {
		return -EPROTO;
	}
    if (cur_blkno == 0) {
        iter->hole_level = 0;
    }
	*blkno = cur_blkno;
	r = 1;

	ext2_blkiter_increment_index(iter);

	return r;
}

static __u32 calculate_hole_size(struct ext2_blkiter *iter)
{
    return MIN(ext2_pow(iter->max_pointers_in_block, iter->hole_level), iter->blocks_to_read);
}

int ext2_blkiter_next_extent(struct ext2_blkiter *iter, struct extent_style_block *extent)
{
    if (iter->blocks_to_read == 0) {
		return 0;
	}
    int blkno;
    int r;
    if (iter->previous_blkno == 0) {
        __u32 hole_size = calculate_hole_size(iter);
        extent->block_count = hole_size;
        extent->blkno = iter->previous_blkno;
        iter->blocks_to_read -= hole_size;
    } else if (iter->previous_blkno > 0) {
        extent->block_count = 1;
        extent->blkno = iter->previous_blkno;
        iter->blocks_to_read--;
    } else {
        r = ext2_blkiter_next(iter, &blkno);
        if (r < 0) {
            return r;
        }
        if (blkno == 0) {
            __u32 hole_size = calculate_hole_size(iter);
            extent->block_count = hole_size;
            extent->blkno = blkno;
            iter->blocks_to_read -= hole_size;
            iter->previous_blkno = blkno;
        } else {
            extent->block_count = 1;
            extent->blkno = blkno;
            iter->blocks_to_read--;
            iter->previous_blkno = blkno;
        }
    }
    while (iter->blocks_to_read > 0) {
        r = ext2_blkiter_next(iter, &blkno);
        if (r < 0) {
            return r;
        }
        if (blkno == 0 && iter->previous_blkno == 0) {
            __u32 hole_size = calculate_hole_size(iter);
            iter->blocks_to_read -= hole_size;
            extent->block_count += hole_size;
            continue;
        }
        if (blkno == iter->previous_blkno + 1 && iter->previous_blkno != 0) {
            extent->block_count++;
            iter->blocks_to_read--;
            continue;
        }
        iter->previous_blkno = blkno;
        break;
    }
    return 1;
}


void ext2_blkiter_free(struct ext2_blkiter *i)
{
	if (i == NULL) {
		return;
	}
    fs_xfree(i->inode);
	for (int j=0; j < LAYER_3; j++) {
        fs_xfree(i->indptr[j].cur_block);
	}
	fs_xfree(i);
}
