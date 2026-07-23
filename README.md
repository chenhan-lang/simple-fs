# simplefs

一个内存型（in-memory）Linux 内核文件系统模块，仅用于学习内核 VFS / 文件系统开发。
挂载后可在挂载点进行创建文件、目录、读写、删除等常规操作；所有数据保存在内存中，
**卸载或拔掉模块后数据全部丢失**。

已在 **Linux 6.3 (aarch64)** 上编译通过。

## 限制

- 最多 64 个 inode（`MAX_INODES`）
- 单个文件最大 4096 字节（`MAX_DATA_SIZE`）
- 不持久化，断电 / 卸载即清空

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

编译成功后会生成 `simplefs.ko` 内核模块。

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

## 文件说明

| 文件          | 说明                          |
| ------------- | ----------------------------- |
| `simplefs.c`  | 文件系统模块源码              |
| `Makefile`    | 内核模块构建脚本              |
| `simplefs.ko` | 编译产物（加载用）            |

## 许可

GPL-2.0
