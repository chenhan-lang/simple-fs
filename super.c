// SPDX-License-Identifier: GPL-2.0
/*
 * Superblock setup, mount/unmount and module glue.
 */

#include <linux/init.h>
#include <linux/module.h>
#include <linux/fs.h>

#include "simplefs.h"

static const struct super_operations simplefs_super_ops = {
	.alloc_inode	= simplefs_alloc_inode,
	.destroy_inode	= simplefs_destroy_inode,
	.evict_inode	= simplefs_evict_inode,
	.put_super	= simplefs_put_super,
};

static int simplefs_fill_super(struct super_block *sb, void *data, int silent)
{
	struct inode *root_inode;
	int root_ino;

	sb->s_magic = SIMPLEFS_MAGIC;
	sb->s_op = &simplefs_super_ops;
	sb->s_maxbytes = MAX_DATA_SIZE;

	root_inode = simplefs_new_inode(sb, S_IFDIR | 0755);
	if (IS_ERR(root_inode))
		return PTR_ERR(root_inode);
	root_ino = SIMPLEFS_I(root_inode)->ino;

	sb->s_root = d_make_root(root_inode);
	if (!sb->s_root) {
		/* d_make_root already iput() the inode on failure */
		simplefs_inode_table[root_ino] = NULL;
		simplefs_free_ino(root_ino);
		return -ENOMEM;
	}
	return 0;
}

static struct dentry *simplefs_mount(struct file_system_type *fs_type,
				     int flags, const char *dev_name, void *data)
{
	return mount_nodev(fs_type, flags, data, simplefs_fill_super);
}

static struct file_system_type simplefs_fs_type = {
	.owner		= THIS_MODULE,
	.name		= "simplefs",
	.mount		= simplefs_mount,
	.kill_sb	= kill_litter_super,
};

static int __init simplefs_init(void)
{
	return register_filesystem(&simplefs_fs_type);
}

static void __exit simplefs_exit(void)
{
	unregister_filesystem(&simplefs_fs_type);
}

module_init(simplefs_init);
module_exit(simplefs_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Your Name");
MODULE_DESCRIPTION("Simple in-memory filesystem (kernel 6.3+)");
