/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (C) 2014-2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

#ifndef F3RP70_M3IO_MODULE_H
#define F3RP70_M3IO_MODULE_H

#include "f3rp70_bus.h"

/* Legacy module type/subtype constants (drivers/f3rp7x/f3rp7x_common.h). */
#define F3RP70_M3IO_TYPE_CLASS_MASK	0xf000U
#define F3RP70_M3IO_TYPE_KIND_MASK	0x0007U
#define F3RP70_M3IO_TYPE_DIO		0x0001U
#define F3RP70_M3IO_TYPE_NDIO		0x0101U
#define F3RP70_M3IO_TYPE_SREG		0x0002U
#define F3RP70_M3IO_TYPE_LREG		0x0004U
#define F3RP70_M3IO_TYPE_BST		0x0040U
#define F3RP70_M3IO_TYPE_LBST		0x0080U
#define F3RP70_M3IO_SUBTYPE_INPUT	0x0001U
#define F3RP70_M3IO_SUBTYPE_OUTPUT	0x0002U
#define F3RP70_M3IO_SUBTYPE_INTERRUPT	0x8000U

/*
 * Legacy I/O module register offsets relative to module base (f3rp7x_io.c).
 * Register space is 16-bit big-endian byte-swapped on ARM32, placing 1-byte
 * registers SOURCE_ACK ($08 odd lane) at 0x09 and MULTI_SETUP ($24 odd lane)
 * at 0x25. CPU_SETUP_VAL (0xc0) enables module access for the CPU slot;
 * MULTI_CPU_VAL (0x40) vs SINGLE_CPU_VAL (0x00) selects multi-CPU arbitration.
 */
#define F3RP70_M3IO_REG_CONTROL		0x04U
#define F3RP70_M3IO_REG_ROUTE		0x08U
#define F3RP70_M3IO_REG_SOURCE_ACK	0x09U
#define F3RP70_M3IO_REG_CPU_SETUP	0x0aU
#define F3RP70_M3IO_REG_MULTI_SETUP	0x25U

#define F3RP70_M3IO_CPU_SETUP_VAL	0xc0U
#define F3RP70_M3IO_MULTI_CPU_VAL	0x40U
#define F3RP70_M3IO_SINGLE_CPU_VAL	0x00U

/* CPU slot 1..4 interrupt route bits occupy bits 7..4 of REG_ROUTE. */
#define F3RP70_M3IO_ROUTE_CPU1_BIT	0x80U

/* 32-bit I/O transfer units: input reads two 16-bit words; output is data+mask. */
#define F3RP70_M3IO_DWORD_BYTES		4U
#define F3RP70_M3IO_DWORD_BITS		32U
#define F3RP70_M3IO_OUTPUT_STRIDE	4U

struct f3rp70_m3io_module_caps {
	unsigned int irq_words;
	unsigned int input_words;
	unsigned int output_words;
	unsigned int mode_words;
	unsigned int register_bytes;
	bool prepared;
	bool zero_ack;
};

int f3rp70_m3io_module_validate_input(const struct f3rp70_bus_module_info *mod,
				      struct f3rp70_m3io_module_caps *caps);
int f3rp70_m3io_module_validate_output(const struct f3rp70_bus_module_info *mod,
				       struct f3rp70_m3io_module_caps *caps);
int f3rp70_m3io_module_validate_mode(const struct f3rp70_bus_module_info *mod,
				     struct f3rp70_m3io_module_caps *caps);
int f3rp70_m3io_module_validate_register(const struct f3rp70_bus_module_info *mod,
					 unsigned int width,
					 struct f3rp70_m3io_module_caps *caps);
int f3rp70_m3io_module_validate_irq(const struct f3rp70_bus_module_info *mod,
				    struct f3rp70_m3io_module_caps *caps);
int f3rp70_m3io_module_resolve_dma(const struct f3rp70_bus_module_info *mod,
				   u32 offset, unsigned int width,
				   unsigned int count, bool is_word_cmd,
				   u32 *io_addr_out, bool *burst_out);
int f3rp70_m3io_module_match_dma_addr(const struct f3rp70_bus_module_info *mods,
				      unsigned int mod_count, u32 raw_io_addr,
				      unsigned int width, unsigned int count,
				      u32 *io_addr_out);

static inline u8 f3rp70_m3io_module_route_value(unsigned int self_slot)
{
	if (!self_slot || self_slot > F3RP70_BUS_CPU_SLOTS)
		return 0;
	return (u8)(F3RP70_M3IO_ROUTE_CPU1_BIT >> (self_slot - 1));
}

#endif
