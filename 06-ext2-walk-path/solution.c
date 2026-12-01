#include <solution.h>
#include <ext2_read_dir.h>
#include <ext2_read_file.h>
#include <fs_malloc.h>
#include <string.h>
#include <stdbool.h>
#include <errno.h>

#define DIR_ENTRY_MAXIMAL_NAME_LENGTH 256
#define END_OF_STRING '\0'
#define PATH_SEPARATOR '/'
#define EXT2_ROOT_INODE 2
#define FILE_INFO_TYPE_DIR 'd'
#define FILE_INFO_TYPE_FILE 'f'



struct fileInfo
{
	int inode_nr;
	char type;
};

struct fileSearcher
{
	const char *target_name;
	struct fileInfo saved_file;
	bool found;
};
static struct fileSearcher search;
static struct fileSearcher *active_search = NULL; 

void report_file(int inode_nr, char type, const char *name)
{
	if (active_search == NULL || active_search->found == true)
	{
		return;
	}
	bool to_copy = true;
	int ind = 0;
	while (name[ind] != END_OF_STRING)
	{
		if (name[ind] != active_search->target_name[ind])
		{
			to_copy = false;
			break;
		}
		ind++;
	}
	if (active_search->target_name[ind] != END_OF_STRING)
	{
		to_copy = false;
	}
	if (to_copy)
	{
		struct fileInfo file_info_copy = {inode_nr, type};
		active_search->saved_file = file_info_copy;
		active_search->found = true;
	}
}

int write_path_part(const char* source, int offset, char* dest)
{
	int ind = 0;
	while (source[offset+ind] != END_OF_STRING 
		&& source[offset+ind] != PATH_SEPARATOR 
		&& ind < DIR_ENTRY_MAXIMAL_NAME_LENGTH)
	{
		dest[ind] = source[offset+ind];
		ind++;
	}
	dest[ind] = END_OF_STRING;
	return ind;
}

int dump_file(int img, const char *path, int out)
{
	int cur_ind = 0;
	int r = 0;
	active_search = &search;
	char* path_part = fs_xmalloc(DIR_ENTRY_MAXIMAL_NAME_LENGTH);
	active_search->target_name = path_part;
	int cur_inode = EXT2_ROOT_INODE;
	while (path[cur_ind] == PATH_SEPARATOR)
	{
		cur_ind++;
		memset(path_part, 0, DIR_ENTRY_MAXIMAL_NAME_LENGTH);
		cur_ind += write_path_part(path, cur_ind, path_part);
		active_search->found = false;
		r = dump_dir(img, cur_inode);
		if (r < 0)
		{
			goto out;
		}
		if (!active_search->found)
		{
			r = -ENOENT;
			goto out;
		}
		if (path[cur_ind] == PATH_SEPARATOR && active_search->saved_file.type != FILE_INFO_TYPE_DIR)
		{
			r = -ENOTDIR;
			goto out;
		}
		cur_inode = active_search->saved_file.inode_nr;
	}
	r = dump_inode_data(img, cur_inode, out);
out:
	active_search = NULL;
	fs_xfree(path_part);
	return r;
}
