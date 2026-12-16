# SPDX-License-Identifier: GPL-2.0-only
CONFIG_F3RP70_M3DEV ?= m
obj-$(CONFIG_F3RP70_M3DEV) += f3rp70-m3dev.o
f3rp70-m3dev-y := f3rp70_m3dev.o f3rp70_m3dev_driver.o f3rp70_m3dev_chrdev.o \
		  f3rp70_m3dev_table.o f3rp70_m3dev_shared.o \
		  f3rp70_m3dev_link.o
ifdef KBUILD_EXTMOD
SRAM_SRC ?= $(src)/../../f3rp70-sram/src
BUS_SRC ?= $(src)/../../f3rp70-bus/src
KBUILD_EXTRA_SYMBOLS ?= $(SRAM_SRC)/Module.symvers $(BUS_SRC)/Module.symvers
else
SRAM_SRC ?= $(srctree)/drivers/f3rp70/f3rp70-sram
BUS_SRC ?= $(srctree)/drivers/f3rp70/f3rp70-bus
endif
ccflags-y += -I$(SRAM_SRC) -I$(BUS_SRC)
