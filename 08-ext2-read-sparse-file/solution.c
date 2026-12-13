#include <solution.h>
#include <ext2_blkiter_extentstyle.h>
#include <fs_malloc.h>
#include <errno.h>
#include <unistd.h>
#include <sys/param.h>


#define COPY_BUF (256 * 1024) // 256 KB is guaranteed to be a multiple of block size

static int dump_extent_style_blk(int img, struct extent_style_block* extent_blk, unsigned long *write_offset,
	unsigned long *file_size, int out, struct ext2_fs* fs)
{
	int r = 1;
	unsigned long block_size = ext2_fs_get_block_size(fs);
	int *buff = fs_xzalloc(COPY_BUF);
	while(*file_size > 0 && extent_blk->block_count > 0) {
		if (extent_blk->blkno == 0) {
			size_t write_size = MIN(COPY_BUF, MIN(*file_size, extent_blk->block_count * block_size));
			r = pwrite(out, buff, write_size, *write_offset);
			if (r < 0) {
				r = -errno;
				goto out;
			}
			extent_blk->block_count -= write_size / block_size;
			*file_size -= write_size;
			*write_offset += write_size;
			continue;
		} 
		size_t read_size = MIN(COPY_BUF, MIN(*file_size, extent_blk->block_count * block_size));
		unsigned long blk_offset = calculate_block_offset_by_block_number(fs, extent_blk->blkno);
		r = pread(img, buff, read_size, blk_offset);
		if (r < 0) {
			r = -errno;
			goto out;
		}
		size_t write_size = r;
		r = pwrite(out, buff, write_size, *write_offset);
		if (r < 0) {
			r = -errno;
			goto out;
		}
		extent_blk->blkno += write_size / block_size;
		extent_blk->block_count -= write_size / block_size;
		*file_size -= write_size;
		*write_offset += write_size;
	}
out:
	fs_xfree(buff);
	return r;
}

int dump_file(int img, int inode_nr, int out)
{
	int r;
	struct ext2_fs *fs = NULL;
	struct ext2_blkiter *i = NULL;
	unsigned long write_offset = 0;

	if ((r = ext2_fs_init(&fs, dup(img)))) {
		return r;
	}
		
	if ((r = ext2_blkiter_init(&i, fs, inode_nr))) {
		ext2_fs_free(fs);
		return r;
	}

	struct extent_style_block extent_block;
	unsigned long file_size = ext2_blkiter_get_file_size(i);

	for (;;) {
		r = ext2_blkiter_next_extent(i, &extent_block);
		if (r < 0) {
			goto out;
		}
		if (r == 0) {
			goto out;
		}

		r = dump_extent_style_blk(img, &extent_block, &write_offset, &file_size, out, fs);
		if (r < 0) {
			goto out;
		}
	}

out:
	ext2_blkiter_free(i);
	ext2_fs_free(fs);
	return r;
}
