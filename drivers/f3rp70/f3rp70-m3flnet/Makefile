# SPDX-License-Identifier: GPL-2.0-only
# Copyright (C) 2026 Tombo Works
CONFIG_F3RP70_M3FLNET ?= m
obj-$(CONFIG_F3RP70_M3FLNET) += f3rp70-m3flnet.o
f3rp70-m3flnet-y := f3rp70_m3flnet_driver.o f3rp70_m3flnet_chrdev.o \
		    f3rp70_m3flnet_proc.o f3rp70_m3flnet_refresh.o \
		    f3rp70_m3flnet_io.o f3rp70_m3flnet_table.o
ifdef KBUILD_EXTMOD
BUS_SRC ?= $(src)/../../f3rp70-bus/src
M3DEV_SRC ?= $(src)/../../f3rp70-m3dev/src
KBUILD_EXTRA_SYMBOLS ?= $(BUS_SRC)/Module.symvers $(M3DEV_SRC)/Module.symvers
else
BUS_SRC ?= $(srctree)/drivers/f3rp70/f3rp70-bus
M3DEV_SRC ?= $(srctree)/drivers/f3rp70/f3rp70-m3dev
endif
ccflags-y += -I$(BUS_SRC) -I$(M3DEV_SRC)
