// SPDX-License-Identifier: GPL-2.0
/*
 * Regular file operations: direct read/write against the per-inode
 * in-memory buffer (no page cache).
 */

#include <linux/slab.h>
#include <linux/uaccess.h>

#include "simplefs.h"

static ssize_t simplefs_read(struct file *filp, char __user *buf, size_t len,
			     loff_t *ppos)
{
	struct inode *inode = file_inode(filp);
	struct simplefs_inode *si = SIMPLEFS_I(inode);
	loff_t pos = *ppos;

	if (pos >= si->size)
		return 0;
	if (pos + len > si->size)
		len = si->size - pos;
	if (copy_to_user(buf, si->data + pos, len))
		return -EFAULT;
	*ppos = pos + len;
	return len;
}

static ssize_t simplefs_write(struct file *filp, const char __user *buf,
			      size_t len, loff_t *ppos)
{
	struct inode *inode = file_inode(filp);
	struct simplefs_inode *si = SIMPLEFS_I(inode);
	loff_t pos = *ppos;

	if (pos >= MAX_DATA_SIZE)
		return -ENOSPC;
	if (pos + len > MAX_DATA_SIZE)
		len = MAX_DATA_SIZE - pos;
	if (!si->data) {
		si->data = kzalloc(MAX_DATA_SIZE, GFP_KERNEL);
		if (!si->data)
			return -ENOMEM;
		si->size = 0;
	}
	if (copy_from_user(si->data + pos, buf, len))
		return -EFAULT;
	*ppos = pos + len;
	if (*ppos > si->size)
		si->size = *ppos;
	inode->i_size = si->size;
	inode->i_mtime = inode->i_ctime = current_time(inode);
	return len;
}

const struct file_operations simplefs_file_ops = {
	.read		= simplefs_read,
	.write		= simplefs_write,
	.llseek		= generic_file_llseek,
};

/* Regular files rely on the generic getattr; no special inode ops needed. */
const struct inode_operations simplefs_file_inode_operations = {
};
