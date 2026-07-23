# simplefs

一个内存型（in-memory）Linux 内核文件系统模块，仅用于学习内核 VFS / 文件系统开发。
挂载后可在挂载点进行创建文件、目录、读写、删除等常规操作；所有数据保存在内存中，
**卸载或拔掉模块后数据全部丢失**。

已在 **Linux 6.3 (aarch64)** 上编译通过。

## 限制

- 最多 64 个 inode（`MAX_INODES`）
- 单个文件最大 4096 字节（`MAX_DATA_SIZE`）
- 不持久化，断电 / 卸载即清空

## 源码结构

按 Linux 内核文件系统的惯例拆分为多个文件：

| 文件          | 职责                                                       |
| ------------- | ---------------------------------------------------------- |
| `simplefs.h`  | 共享结构体、常量、`SIMPLEFS_I()` 宏与跨文件声明            |
| `super.c`     | 超级块初始化、挂载/卸载、`file_system_type` 注册、模块入口 |
| `inode.c`     | inode 号分配、全局 inode 表、VFS inode 生命周期与 `iget`/`new_inode` |
| `namei.c`     | 目录的 inode 操作：lookup / create / mkdir / mknod / unlink / rmdir |
| `file.c`      | 普通文件操作：read / write（直接读写内存缓冲，无页缓存）  |
| `dir.c`       | 目录文件操作：readdir（`iterate_shared`）                 |
| `Makefile`    | 内核模块构建脚本                                           |

## 依赖

需要与**当前运行内核版本一致**的内核开发头文件（kernel-devel）。

```bash
# Fedora / RHEL
sudo dnf install kernel-devel-$(uname -r) make gcc

# 确认 build 目录存在
ls /lib/modules/$(uname -r)/build
```

## 编译

```bash
cd ~/simple-fs
make
```

编译成功后会生成 `simplefs.ko` 内核模块（由 `super.o inode.o namei.o file.o dir.o` 链接而成）。

编译时可能出现两条**可忽略**的提示：

- `the compiler differs from the one used to build the kernel`
  —— 当前 gcc 小版本与构建内核时的 gcc 不一致，模块仍可正常加载。
- `Skipping BTF generation ... due to unavailability of vmlinux`
  —— build 目录里没有 `vmlinux`，无法生成 BTF 调试信息，不影响模块本身。

清理构建产物：

```bash
make clean
```

## 使用

### 1. 加载模块

```bash
sudo insmod simplefs.ko

# 确认已加载
lsmod | grep simplefs
```

### 2. 挂载

```bash
sudo mkdir -p /mnt/simplefs
sudo mount -t simplefs none /mnt/simplefs
```

挂载点需要一个目录，设备字段用 `none`（因为是基于内存的 `mount_nodev`）。

### 3. 操作

```bash
cd /mnt/simplefs

# 创建并写入文件
sudo sh -c 'echo hello > a.txt'
cat a.txt

# 创建目录、嵌套
sudo mkdir dir1
sudo sh -c 'echo world > dir1/b.txt'
cat dir1/b.txt

# 删除
sudo rm a.txt
sudo rmdir dir1
```

### 4. 卸载与拔除模块

```bash
sudo umount /mnt/simplefs
sudo rmmod simplefs
```

查看内核日志排查问题：

```bash
dmesg | tail
```

## 许可

GPL-2.0
