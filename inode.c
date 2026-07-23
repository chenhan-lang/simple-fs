// SPDX-License-Identifier: GPL-2.0
/*
 * Inode number allocation, the global inode store, and the VFS inode
 * lifecycle (alloc / destroy / evict) plus the helpers used to look up
 * and create inodes.
 */

#include <linux/slab.h>
#include <linux/spinlock.h>

#include "simplefs.h"
#include <linux/mnt_idmapping.h>	/* needs struct super_block from fs.h */

/* Global inode store and its lock. */
static DEFINE_SPINLOCK(simplefs_inode_lock);
struct simplefs_inode *simplefs_inode_table[MAX_INODES];

int simplefs_alloc_ino(void)
{
	int i;

	spin_lock(&simplefs_inode_lock);
	for (i = 0; i < MAX_INODES; i++)
		if (!simplefs_inode_table[i]) {
			simplefs_inode_table[i] = (struct simplefs_inode *)1; /* placeholder */
			spin_unlock(&simplefs_inode_lock);
			return i;
		}
	spin_unlock(&simplefs_inode_lock);
	return -ENOSPC;
}

void simplefs_free_ino(int ino)
{
	if (ino >= 0 && ino < MAX_INODES) {
		spin_lock(&simplefs_inode_lock);
		simplefs_inode_table[ino] = NULL;
		spin_unlock(&simplefs_inode_lock);
	}
}

/* ---- super_operations: inode lifecycle ---- */

struct inode *simplefs_alloc_inode(struct super_block *sb)
{
	struct simplefs_inode *si = kzalloc(sizeof(*si), GFP_KERNEL);

	if (!si)
		return NULL;

	/*
	 * kzalloc() bypasses the VFS inode slab constructor, so the list heads
	 * and address_space embedded in vfs_inode are left zeroed rather than
	 * initialised. inode_init_always() -- run by new_inode() after us --
	 * does not set those up either. Call inode_init_once() to do the same
	 * job the slab constructor would. Without it, the zeroed i_lru and
	 * i_data.private_list trip BUG_ONs in iput_final()/clear_inode() when
	 * the inode is torn down at unmount.
	 */
	inode_init_once(&si->vfs_inode);

	INIT_LIST_HEAD(&si->children);
	si->ino = -1;
	return &si->vfs_inode;
}

void simplefs_destroy_inode(struct inode *inode)
{
	kfree(SIMPLEFS_I(inode));
}

void simplefs_evict_inode(struct inode *inode)
{
	struct simplefs_inode *si = SIMPLEFS_I(inode);

	kfree(si->data);
	si->data = NULL;
	clear_inode(inode);
}

/* Called on unmount: drop our view of the inode store. */
void simplefs_put_super(struct super_block *sb)
{
	int i;

	spin_lock(&simplefs_inode_lock);
	for (i = 0; i < MAX_INODES; i++)
		simplefs_inode_table[i] = NULL;
	spin_unlock(&simplefs_inode_lock);
}

/* ---- inode helpers ---- */

struct inode *simplefs_iget(struct super_block *sb, int ino)
{
	struct simplefs_inode *si;

	if (ino < 0 || ino >= MAX_INODES)
		return ERR_PTR(-ENOENT);
	si = simplefs_inode_table[ino];
	if (!si || si == (void *)1)
		return ERR_PTR(-ENOENT);
	/*
	 * The inode was created and pinned via dget() in mknod, so it is
	 * still cached: just grab a reference instead of re-creating it.
	 */
	return igrab(&si->vfs_inode);
}

struct inode *simplefs_new_inode(struct super_block *sb, umode_t mode)
{
	struct simplefs_inode *si;
	struct inode *inode;
	int ino;

	ino = simplefs_alloc_ino();
	if (ino < 0)
		return ERR_PTR(ino);

	inode = new_inode(sb);
	if (!inode) {
		simplefs_free_ino(ino);
		return ERR_PTR(-ENOMEM);
	}

	si = SIMPLEFS_I(inode);
	si->ino = ino;
	si->mode = mode;
	si->size = 0;
	si->data = NULL;

	inode_init_owner(&nop_mnt_idmap, inode, NULL, mode);
	inode->i_ino = ino;
	if (S_ISDIR(mode)) {
		inode->i_op = &simplefs_dir_inode_operations;
		inode->i_fop = &simplefs_dir_ops;
		set_nlink(inode, 2);		/* . and self */
	} else {
		inode->i_op = &simplefs_file_inode_operations;
		inode->i_fop = &simplefs_file_ops;
		set_nlink(inode, 1);
	}
	inode->i_atime = inode->i_mtime = inode->i_ctime = current_time(inode);

	simplefs_inode_table[ino] = si;
	return inode;
}
