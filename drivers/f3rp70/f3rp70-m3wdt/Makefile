# SPDX-License-Identifier: GPL-2.0-only
CONFIG_F3RP70_M3WDT ?= m
obj-$(CONFIG_F3RP70_M3WDT) += f3rp70-m3wdt.o
f3rp70-m3wdt-y := f3rp70_m3wdt_driver.o f3rp70_m3wdt_chrdev.o \
		  f3rp70_m3wdt_state.o
ifdef KBUILD_EXTMOD
BUS_SRC ?= $(src)/../../f3rp70-bus/src
KBUILD_EXTRA_SYMBOLS ?= $(BUS_SRC)/Module.symvers
else
BUS_SRC ?= $(srctree)/drivers/f3rp70/f3rp70-bus
endif
ccflags-y += -I$(BUS_SRC)
