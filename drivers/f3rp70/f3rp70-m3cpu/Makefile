# SPDX-License-Identifier: GPL-2.0-only
CONFIG_F3RP70_M3CPU ?= m
obj-$(CONFIG_F3RP70_M3CPU) += f3rp70-m3cpu.o
f3rp70-m3cpu-y := f3rp70_m3cpu.o f3rp70_m3cpu_driver.o f3rp70_m3cpu_chrdev.o \
		  f3rp70_m3cpu_event.o f3rp70_m3cpu_client.o \
		  f3rp70_m3cpu_signal.o f3rp70_m3cpu_event_ring.o \
		  f3rp70_m3cpu_mcmd.o
ifdef KBUILD_EXTMOD
BUS_SRC ?= $(src)/../../f3rp70-bus/src
SYSHW_SRC ?= $(src)/../../f3rp70-syshw/src
KBUILD_EXTRA_SYMBOLS ?= $(BUS_SRC)/Module.symvers $(SYSHW_SRC)/Module.symvers
else
BUS_SRC ?= $(srctree)/drivers/f3rp70/f3rp70-bus
SYSHW_SRC ?= $(srctree)/drivers/f3rp70/f3rp70-syshw
endif
ccflags-y += -I$(BUS_SRC) -I$(SYSHW_SRC)
