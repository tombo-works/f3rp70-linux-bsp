# SPDX-License-Identifier: GPL-2.0-only
# Copyright (C) 2026 Tombo Works
CONFIG_F3RP70_M3MCOM ?= m
obj-$(CONFIG_F3RP70_M3MCOM) += f3rp70-m3mcom.o
f3rp70-m3mcom-y := f3rp70_m3mcom_driver.o f3rp70_m3mcom_chrdev.o \
		   f3rp70_m3mcom_server.o f3rp70_m3mcom_ops.o \
		   f3rp70_m3mcom_cmd.o f3rp70_m3mcom_dev.o
ifdef KBUILD_EXTMOD
BUS_SRC ?= $(src)/../../f3rp70-bus/src
M3CPU_SRC ?= $(src)/../../f3rp70-m3cpu/src
M3DEV_SRC ?= $(src)/../../f3rp70-m3dev/src
M3IO_SRC ?= $(src)/../../f3rp70-m3io/src
KBUILD_EXTRA_SYMBOLS ?= $(BUS_SRC)/Module.symvers $(M3CPU_SRC)/Module.symvers \
			$(M3DEV_SRC)/Module.symvers $(M3IO_SRC)/Module.symvers
else
BUS_SRC ?= $(srctree)/drivers/f3rp70/f3rp70-bus
M3CPU_SRC ?= $(srctree)/drivers/f3rp70/f3rp70-m3cpu
M3DEV_SRC ?= $(srctree)/drivers/f3rp70/f3rp70-m3dev
M3IO_SRC ?= $(srctree)/drivers/f3rp70/f3rp70-m3io
endif
ccflags-y += -I$(BUS_SRC) -I$(M3CPU_SRC) -I$(M3DEV_SRC) -I$(M3IO_SRC)
