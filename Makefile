obj-m += simplefs.o
simplefs-y := super.o inode.o namei.o file.o dir.o

KDIR ?= /lib/modules/$(shell uname -r)/build

all:
	make -C $(KDIR) M=$(PWD) modules

clean:
	make -C $(KDIR) M=$(PWD) clean
