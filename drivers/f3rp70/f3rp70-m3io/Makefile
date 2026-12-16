# SPDX-License-Identifier: GPL-2.0-only
CONFIG_F3RP70_M3IO ?= m
obj-$(CONFIG_F3RP70_M3IO) += f3rp70-m3io.o
f3rp70-m3io-y := f3rp70_m3io.o f3rp70_m3io_driver.o f3rp70_m3io_chrdev.o \
		f3rp70_m3io_access.o f3rp70_m3io_dma.o f3rp70_m3io_irq.o \
		f3rp70_m3io_module.o f3rp70_m3io_irq_msg.o
ifdef KBUILD_EXTMOD
BUS_SRC ?= $(src)/../../f3rp70-bus/src
SRAM_SRC ?= $(src)/../../f3rp70-sram/src
SYSHW_SRC ?= $(src)/../../f3rp70-syshw/src
KBUILD_EXTRA_SYMBOLS ?= $(BUS_SRC)/Module.symvers $(SRAM_SRC)/Module.symvers \
			$(SYSHW_SRC)/Module.symvers
else
BUS_SRC ?= $(srctree)/drivers/f3rp70/f3rp70-bus
SRAM_SRC ?= $(srctree)/drivers/f3rp70/f3rp70-sram
SYSHW_SRC ?= $(srctree)/drivers/f3rp70/f3rp70-syshw
endif
ccflags-y += -I$(BUS_SRC) -I$(SRAM_SRC) -I$(SYSHW_SRC)
