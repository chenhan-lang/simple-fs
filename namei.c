// SPDX-License-Identifier: GPL-2.0
/*
 * Name-related directory inode operations: lookup, create/mkdir/mknod,
 * unlink/rmdir. These are the directory inode_operations.
 */

#include <linux/slab.h>
#include <linux/string.h>

#include "simplefs.h"

/* Find a directory entry by name within @dir. */
static struct simplefs_dir_entry *simplefs_find_entry(struct simplefs_inode *dir,
						      const char *name)
{
	struct simplefs_dir_entry *de;

	list_for_each_entry(de, &dir->children, list)
		if (strcmp(de->name, name) == 0)
			return de;
	return NULL;
}

static int simplefs_mknod(struct mnt_idmap *idmap, struct inode *dir,
			  struct dentry *dentry, umode_t mode, dev_t dev)
{
	struct simplefs_inode *parent = SIMPLEFS_I(dir);
	struct simplefs_dir_entry *de;
	struct inode *inode;

	inode = simplefs_new_inode(dir->i_sb, mode);
	if (IS_ERR(inode))
		return PTR_ERR(inode);

	de = kzalloc(sizeof(*de), GFP_KERNEL);
	if (!de) {
		int ino = SIMPLEFS_I(inode)->ino;

		simplefs_inode_table[ino] = NULL;
		simplefs_free_ino(ino);
		iput(inode);
		return -ENOMEM;
	}
	strlcpy(de->name, dentry->d_name.name, NAME_MAX);
	de->ino = SIMPLEFS_I(inode)->ino;
	list_add_tail(&de->list, &parent->children);

	if (S_ISDIR(mode))
		inc_nlink(dir);
	dir->i_mtime = dir->i_ctime = current_time(dir);

	d_instantiate(dentry, inode);
	dget(dentry);			/* pin dentry so the inode stays cached */
	return 0;
}

static int simplefs_create(struct mnt_idmap *idmap, struct inode *dir,
			   struct dentry *dentry, umode_t mode, bool excl)
{
	return simplefs_mknod(idmap, dir, dentry, mode | S_IFREG, 0);
}

static int simplefs_mkdir(struct mnt_idmap *idmap, struct inode *dir,
			  struct dentry *dentry, umode_t mode)
{
	return simplefs_mknod(idmap, dir, dentry, mode | S_IFDIR, 0);
}

static struct dentry *simplefs_lookup(struct inode *dir, struct dentry *dentry,
				      unsigned int flags)
{
	struct simplefs_inode *si = SIMPLEFS_I(dir);
	struct simplefs_dir_entry *de;
	struct inode *inode = NULL;

	de = simplefs_find_entry(si, dentry->d_name.name);
	if (de) {
		inode = simplefs_iget(dir->i_sb, de->ino);
		if (IS_ERR(inode))
			return ERR_CAST(inode);
	}
	return d_splice_alias(inode, dentry);
}

static int simplefs_unlink(struct inode *dir, struct dentry *dentry)
{
	struct simplefs_inode *si = SIMPLEFS_I(dir);
	struct simplefs_dir_entry *de;
	struct inode *inode = d_inode(dentry);
	int ino;

	de = simplefs_find_entry(si, dentry->d_name.name);
	if (!de)
		return -ENOENT;
	ino = de->ino;

	if (inode && S_ISDIR(inode->i_mode) &&
	    !list_empty(&SIMPLEFS_I(inode)->children))
		return -ENOTEMPTY;

	list_del(&de->list);
	kfree(de);

	simplefs_inode_table[ino] = NULL;
	simplefs_free_ino(ino);

	if (S_ISDIR(inode->i_mode))
		drop_nlink(dir);
	drop_nlink(inode);
	dir->i_mtime = dir->i_ctime = current_time(dir);

	d_drop(dentry);
	dput(dentry);			/* matches the dget() from mknod */
	return 0;
}

static int simplefs_rmdir(struct inode *dir, struct dentry *dentry)
{
	return simplefs_unlink(dir, dentry);
}

const struct inode_operations simplefs_dir_inode_operations = {
	.lookup		= simplefs_lookup,
	.create		= simplefs_create,
	.mkdir		= simplefs_mkdir,
	.unlink		= simplefs_unlink,
	.rmdir		= simplefs_rmdir,
	.mknod		= simplefs_mknod,
};
