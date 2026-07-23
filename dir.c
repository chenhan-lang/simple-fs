// SPDX-License-Identifier: GPL-2.0
/*
 * Directory file operations: reading directory entries (readdir).
 */

#include <linux/string.h>

#include "simplefs.h"

static int simplefs_iterate(struct file *filp, struct dir_context *ctx)
{
	struct inode *inode = file_inode(filp);
	struct simplefs_inode *si = SIMPLEFS_I(inode);
	struct simplefs_dir_entry *de;
	loff_t pos = ctx->pos;

	if (pos < 0)
		return 0;
	if (pos == 0) {
		if (!dir_emit(ctx, ".", 1, inode->i_ino, DT_DIR))
			return 0;
		ctx->pos = 1;
		pos = 1;
	}
	if (pos == 1) {
		if (!dir_emit(ctx, "..", 2, parent_ino(filp->f_path.dentry), DT_DIR))
			return 0;
		ctx->pos = 2;
		pos = 2;
	}
	pos -= 2;
	list_for_each_entry(de, &si->children, list) {
		if (pos-- > 0)
			continue;
		if (!dir_emit(ctx, de->name, strlen(de->name), de->ino, DT_UNKNOWN))
			return 0;
		ctx->pos++;
	}
	return 0;
}

const struct file_operations simplefs_dir_ops = {
	.iterate_shared	= simplefs_iterate,
	.llseek		= generic_file_llseek,
	.read		= generic_read_dir,
};
