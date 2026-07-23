// SPDX-License-Identifier: GPL-2.0
#include <linux/init.h>
#include <linux/module.h>
#include <linux/fs.h>
#include <linux/slab.h>
#include <linux/uaccess.h>
#include <linux/string.h>
#include <linux/namei.h>
#include <linux/version.h>
#include <linux/mnt_idmapping.h>   // for nop_mnt_idmap (kernel 6.3+)

#define SIMPLEFS_MAGIC  0x53494D50
#define MAX_INODES      64
#define MAX_DATA_SIZE   4096

struct simplefs_inode {
	int ino;
	umode_t mode;
	size_t size;
	char *data;
	struct list_head children;     // for directory
	struct inode vfs_inode;
};

struct simplefs_dir_entry {
	struct list_head list;
	char name[NAME_MAX];
	int ino;
};

static struct simplefs_inode *inode_table[MAX_INODES];
static DEFINE_SPINLOCK(simplefs_inode_lock);

static int alloc_ino(void)
{
	int i;
	spin_lock(&simplefs_inode_lock);
	for (i = 0; i < MAX_INODES; i++)
		if (!inode_table[i]) {
			inode_table[i] = (struct simplefs_inode *)1; // placeholder
			spin_unlock(&simplefs_inode_lock);
			return i;
		}
	spin_unlock(&simplefs_inode_lock);
	return -ENOSPC;
}

static void free_ino(int ino)
{
	if (ino >= 0 && ino < MAX_INODES) {
		spin_lock(&simplefs_inode_lock);
		inode_table[ino] = NULL;
		spin_unlock(&simplefs_inode_lock);
	}
}

static struct simplefs_inode *get_si(struct inode *inode)
{
	return container_of(inode, struct simplefs_inode, vfs_inode);
}

/* ---------- forward declarations ---------- */
static const struct inode_operations simplefs_dir_inode_operations;
static const struct inode_operations simplefs_file_inode_operations;
static const struct file_operations simplefs_dir_ops;
static const struct file_operations simplefs_file_ops;

/* ---------- super operations ---------- */
static struct inode *simplefs_alloc_inode(struct super_block *sb)
{
	struct simplefs_inode *si = kzalloc(sizeof(*si), GFP_KERNEL);
	if (!si)
		return NULL;
	INIT_LIST_HEAD(&si->children);
	si->ino = -1;
	return &si->vfs_inode;
}

static void simplefs_destroy_inode(struct inode *inode)
{
	struct simplefs_inode *si = get_si(inode);
	kfree(si);
}

static void simplefs_evict_inode(struct inode *inode)
{
	struct simplefs_inode *si = get_si(inode);
	kfree(si->data);
	si->data = NULL;
	clear_inode(inode);
}

static void simplefs_put_super(struct super_block *sb)
{
	int i;
	spin_lock(&simplefs_inode_lock);
	for (i = 0; i < MAX_INODES; i++)
		inode_table[i] = NULL;
	spin_unlock(&simplefs_inode_lock);
}

static const struct super_operations simplefs_super_ops = {
	.alloc_inode    = simplefs_alloc_inode,
	.destroy_inode  = simplefs_destroy_inode,
	.evict_inode    = simplefs_evict_inode,
	.put_super      = simplefs_put_super,
};

/* ---------- file operations ---------- */
static ssize_t simplefs_read(struct file *filp, char __user *buf, size_t len, loff_t *ppos)
{
	struct inode *inode = file_inode(filp);
	struct simplefs_inode *si = get_si(inode);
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

static ssize_t simplefs_write(struct file *filp, const char __user *buf, size_t len, loff_t *ppos)
{
	struct inode *inode = file_inode(filp);
	struct simplefs_inode *si = get_si(inode);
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

static const struct file_operations simplefs_file_ops = {
	.read    = simplefs_read,
	.write   = simplefs_write,
	.llseek  = generic_file_llseek,
};

/* ---------- directory helpers ---------- */
static struct simplefs_dir_entry *find_entry(struct simplefs_inode *dir, const char *name)
{
	struct simplefs_dir_entry *de;
	list_for_each_entry(de, &dir->children, list)
		if (strcmp(de->name, name) == 0)
			return de;
	return NULL;
}

static int simplefs_iterate(struct file *filp, struct dir_context *ctx)
{
	struct inode *inode = file_inode(filp);
	struct simplefs_inode *si = get_si(inode);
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

static const struct file_operations simplefs_dir_ops = {
	.iterate_shared = simplefs_iterate,
	.llseek         = generic_file_llseek,
	.read           = generic_read_dir,
};

/* ---------- inode helpers ---------- */
static struct inode *simplefs_iget(struct super_block *sb, int ino)
{
	struct simplefs_inode *si;

	if (ino < 0 || ino >= MAX_INODES)
		return ERR_PTR(-ENOENT);
	si = inode_table[ino];
	if (!si || si == (void *)1)
		return ERR_PTR(-ENOENT);
	/* The inode was created and pinned via dget() in mknod, so it is
	 * still cached: just grab a reference instead of re-creating it. */
	return igrab(&si->vfs_inode);
}

static struct inode *simplefs_new_inode(struct super_block *sb, umode_t mode)
{
	struct simplefs_inode *si;
	struct inode *inode;
	int ino;

	ino = alloc_ino();
	if (ino < 0)
		return ERR_PTR(ino);

	inode = new_inode(sb);
	if (!inode) {
		free_ino(ino);
		return ERR_PTR(-ENOMEM);
	}

	si = get_si(inode);
	si->ino = ino;
	si->mode = mode;
	si->size = 0;
	si->data = NULL;

	inode_init_owner(&nop_mnt_idmap, inode, NULL, mode);
	inode->i_ino = ino;
	if (S_ISDIR(mode)) {
		inode->i_op = &simplefs_dir_inode_operations;
		inode->i_fop = &simplefs_dir_ops;
		set_nlink(inode, 2);            /* . and self */
	} else {
		inode->i_op = &simplefs_file_inode_operations;
		inode->i_fop = &simplefs_file_ops;
		set_nlink(inode, 1);
	}
	inode->i_atime = inode->i_mtime = inode->i_ctime = current_time(inode);

	inode_table[ino] = si;
	return inode;
}

static int simplefs_mknod(struct mnt_idmap *idmap, struct inode *dir,
			  struct dentry *dentry, umode_t mode, dev_t dev)
{
	struct simplefs_inode *parent = get_si(dir);
	struct simplefs_dir_entry *de;
	struct inode *inode;

	inode = simplefs_new_inode(dir->i_sb, mode);
	if (IS_ERR(inode))
		return PTR_ERR(inode);

	de = kzalloc(sizeof(*de), GFP_KERNEL);
	if (!de) {
		int ino = get_si(inode)->ino;
		inode_table[ino] = NULL;
		free_ino(ino);
		iput(inode);
		return -ENOMEM;
	}
	strlcpy(de->name, dentry->d_name.name, NAME_MAX);
	de->ino = get_si(inode)->ino;
	list_add_tail(&de->list, &parent->children);

	if (S_ISDIR(mode))
		inc_nlink(dir);
	dir->i_mtime = dir->i_ctime = current_time(dir);

	d_instantiate(dentry, inode);
	dget(dentry);                        /* pin dentry so the inode stays cached */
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
	struct simplefs_inode *si = get_si(dir);
	struct simplefs_dir_entry *de;
	struct inode *inode = NULL;

	de = find_entry(si, dentry->d_name.name);
	if (de) {
		inode = simplefs_iget(dir->i_sb, de->ino);
		if (IS_ERR(inode))
			return ERR_CAST(inode);
	}
	return d_splice_alias(inode, dentry);
}

static int simplefs_unlink(struct inode *dir, struct dentry *dentry)
{
	struct simplefs_inode *si = get_si(dir);
	struct simplefs_dir_entry *de;
	struct inode *inode = d_inode(dentry);
	int ino;

	de = find_entry(si, dentry->d_name.name);
	if (!de)
		return -ENOENT;
	ino = de->ino;

	if (inode && S_ISDIR(inode->i_mode) && !list_empty(&get_si(inode)->children))
		return -ENOTEMPTY;

	list_del(&de->list);
	kfree(de);

	inode_table[ino] = NULL;
	free_ino(ino);

	if (S_ISDIR(inode->i_mode))
		drop_nlink(dir);
	drop_nlink(inode);
	dir->i_mtime = dir->i_ctime = current_time(dir);

	d_drop(dentry);
	dput(dentry);                        /* matches the dget() from mknod */
	return 0;
}

static int simplefs_rmdir(struct inode *dir, struct dentry *dentry)
{
	return simplefs_unlink(dir, dentry);
}

static const struct inode_operations simplefs_dir_inode_operations = {
	.lookup  = simplefs_lookup,
	.create  = simplefs_create,
	.mkdir   = simplefs_mkdir,
	.unlink  = simplefs_unlink,
	.rmdir   = simplefs_rmdir,
	.mknod   = simplefs_mknod,
};

static const struct inode_operations simplefs_file_inode_operations = {
	/* default getattr is sufficient */
};

/* ---------- mount ---------- */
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
	root_ino = get_si(root_inode)->ino;

	sb->s_root = d_make_root(root_inode);
	if (!sb->s_root) {
		/* d_make_root already iput() the inode on failure */
		inode_table[root_ino] = NULL;
		free_ino(root_ino);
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
	.owner    = THIS_MODULE,
	.name     = "simplefs",
	.mount    = simplefs_mount,
	.kill_sb  = kill_litter_super,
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
