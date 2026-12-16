# SPDX-License-Identifier: GPL-2.0-only
CONFIG_F3RP70_M3RAS ?= m
obj-$(CONFIG_F3RP70_M3RAS) += f3rp70-m3ras.o
f3rp70-m3ras-y := f3rp70_m3ras_driver.o f3rp70_m3ras_chrdev.o \
		  f3rp70_m3ras_alarm.o f3rp70_m3ras_lr.o
ifdef KBUILD_EXTMOD
BUS_SRC ?= $(src)/../../f3rp70-bus/src
SRAM_SRC ?= $(src)/../../f3rp70-sram/src
KBUILD_EXTRA_SYMBOLS ?= $(BUS_SRC)/Module.symvers $(SRAM_SRC)/Module.symvers
else
BUS_SRC ?= $(srctree)/drivers/f3rp70/f3rp70-bus
SRAM_SRC ?= $(srctree)/drivers/f3rp70/f3rp70-sram
endif
ccflags-y += -I$(BUS_SRC) -I$(SRAM_SRC)
