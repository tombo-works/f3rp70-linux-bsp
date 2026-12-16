# SPDX-License-Identifier: GPL-2.0-only
CONFIG_F3RP70_M3SYSCTL ?= m
obj-$(CONFIG_F3RP70_M3SYSCTL) += f3rp70-m3sysctl.o
f3rp70-m3sysctl-y := f3rp70_m3sysctl_driver.o \
	f3rp70_m3sysctl_log.o \
	f3rp70_m3sysctl_led.o \
	f3rp70_m3sysctl_sd.o \
	f3rp70_m3sysctl_chrdev.o
ifdef KBUILD_EXTMOD
SRAM_SRC ?= $(src)/../../f3rp70-sram/src
SYSHW_SRC ?= $(src)/../../f3rp70-syshw/src
KBUILD_EXTRA_SYMBOLS ?= $(SRAM_SRC)/Module.symvers $(SYSHW_SRC)/Module.symvers
else
SRAM_SRC ?= $(srctree)/drivers/f3rp70/f3rp70-sram
SYSHW_SRC ?= $(srctree)/drivers/f3rp70/f3rp70-syshw
endif
ccflags-y += -I$(SRAM_SRC) -I$(SYSHW_SRC)

ifndef KERNELRELEASE
all:
	$(MAKE) -C $(KDIR) M=$(PWD) modules

clean:
	$(MAKE) -C $(KDIR) M=$(PWD) clean
endif
