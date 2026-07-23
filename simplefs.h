/* SPDX-License-Identifier: GPL-2.0 */
/*
 * simplefs - a tiny in-memory filesystem.
 *
 * Shared definitions and cross-file declarations.
 */
#ifndef _SIMPLEFS_H
#define _SIMPLEFS_H

#include <linux/fs.h>
#include <linux/list.h>
#include <linux/limits.h>

#define SIMPLEFS_MAGIC	0x53494D50
#define MAX_INODES	64
#define MAX_DATA_SIZE	4096

/*
 * Per-inode private data, embedded in the VFS inode.
 * Directory contents live in the @children list; regular-file contents
 * live in the @data buffer (up to MAX_DATA_SIZE bytes).
 */
struct simplefs_inode {
	int			ino;
	umode_t			mode;
	size_t			size;
	char			*data;
	struct list_head	children;	/* directory entry list */
	struct inode		vfs_inode;
};

/* One directory entry: a name and the child inode number it points at. */
struct simplefs_dir_entry {
	struct list_head	list;
	char			name[NAME_MAX];
	int			ino;
};

/* Get the simplefs private data from a VFS inode. */
static inline struct simplefs_inode *SIMPLEFS_I(struct inode *inode)
{
	return container_of(inode, struct simplefs_inode, vfs_inode);
}

/* Global in-memory inode store, indexed by inode number. */
extern struct simplefs_inode *simplefs_inode_table[MAX_INODES];

/* inode.c - inode number allocation and VFS inode lifecycle */
int	 simplefs_alloc_ino(void);
void	 simplefs_free_ino(int ino);
struct inode *simplefs_iget(struct super_block *sb, int ino);
struct inode *simplefs_new_inode(struct super_block *sb, umode_t mode);

/* super_operations callbacks implemented in inode.c */
struct inode *simplefs_alloc_inode(struct super_block *sb);
void	 simplefs_destroy_inode(struct inode *inode);
void	 simplefs_evict_inode(struct inode *inode);
void	 simplefs_put_super(struct super_block *sb);

/* namei.c */
extern const struct inode_operations simplefs_dir_inode_operations;

/* file.c */
extern const struct inode_operations simplefs_file_inode_operations;
extern const struct file_operations simplefs_file_ops;

/* dir.c */
extern const struct file_operations simplefs_dir_ops;

#endif /* _SIMPLEFS_H */
