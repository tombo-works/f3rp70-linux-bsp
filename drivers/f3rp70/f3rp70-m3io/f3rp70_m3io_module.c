// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2014-2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

#ifdef __KERNEL__
#include <linux/errno.h>
#else
#include <errno.h>
#endif

#include "f3rp70_m3io_module.h"

static bool f3rp70_m3io_module_window_valid(const struct f3rp70_bus_module_info *mod,
					    unsigned int *span_out)
{
	unsigned int span;

	if (mod->prepared > 1 || mod->end < mod->address || (mod->address & 1))
		return false;
	span = mod->end - mod->address;
	if (span > F3RP70_BUS_ADDRESS_MASK - (mod->address & F3RP70_BUS_ADDRESS_MASK))
		return false;
	*span_out = span;
	return true;
}

static bool f3rp70_m3io_module_region_valid(u32 address, unsigned int span,
					    unsigned int offset,
					    unsigned int bytes,
					    unsigned int align)
{
	if (!bytes || (bytes & (align - 1U)) ||
	    ((address + offset) & (align - 1U)) ||
	    offset > span || bytes - 1U > span - offset)
		return false;
	return true;
}

int f3rp70_m3io_module_validate_input(const struct f3rp70_bus_module_info *mod,
				      struct f3rp70_m3io_module_caps *caps)
{
	unsigned int span, read_bytes;

	if (!mod)
		return -EINVAL;
	if (!mod->type || !mod->name)
		return -ENODEV;
	/* Match 4.14 calcDataOffset(ACC_IN_RELAY): gate on xnm != 0 (exclude CPU/EXTR). */
	if ((mod->type & F3RP70_M3IO_TYPE_CLASS_MASK) || !mod->input_bytes)
		return -EOPNOTSUPP;
	if ((mod->input_bytes & 1) || !f3rp70_m3io_module_window_valid(mod, &span) ||
	    span < F3RP70_M3IO_REG_MULTI_SETUP)
		return -EINVAL;

	/* Input words are read via 32-bit bus transfers (two 16-bit words each). */
	read_bytes = (mod->input_bytes + F3RP70_M3IO_DWORD_BYTES - 1U) &
		     ~(F3RP70_M3IO_DWORD_BYTES - 1U);
	if (!f3rp70_m3io_module_region_valid(mod->address, span,
					     mod->input_offset, read_bytes,
					     F3RP70_M3IO_DWORD_BYTES))
		return -EINVAL;

	if (caps) {
		*caps = (struct f3rp70_m3io_module_caps) {
			.input_words = mod->input_bytes / F3RP70_BUS_WORD_BYTES,
			.prepared = mod->prepared != 0,
		};
	}
	return 0;
}

int f3rp70_m3io_module_validate_output(const struct f3rp70_bus_module_info *mod,
				       struct f3rp70_m3io_module_caps *caps)
{
	unsigned int span;

	if (!mod)
		return -EINVAL;
	if (!mod->type || !mod->name)
		return -ENODEV;
	/* Match 4.14 calcDataOffset(ACC_OUT_RELAY): gate on ynm != 0 (exclude CPU/EXTR). */
	if ((mod->type & F3RP70_M3IO_TYPE_CLASS_MASK) || !mod->output_bytes)
		return -EOPNOTSUPP;
	if (!f3rp70_m3io_module_window_valid(mod, &span) ||
	    span < F3RP70_M3IO_REG_MULTI_SETUP ||
	    !f3rp70_m3io_module_region_valid(mod->address, span,
					     mod->output_offset,
					     mod->output_bytes,
					     F3RP70_M3IO_OUTPUT_STRIDE))
		return -EINVAL;

	if (caps) {
		*caps = (struct f3rp70_m3io_module_caps) {
			.output_words = mod->output_bytes /
					F3RP70_M3IO_OUTPUT_STRIDE,
			.prepared = mod->prepared != 0,
		};
	}
	return 0;
}

int f3rp70_m3io_module_validate_mode(const struct f3rp70_bus_module_info *mod,
				     struct f3rp70_m3io_module_caps *caps)
{
	unsigned int span;

	if (!mod)
		return -EINVAL;
	if (!mod->type || !mod->name)
		return -ENODEV;
	if ((mod->type & F3RP70_M3IO_TYPE_CLASS_MASK) || !mod->mode_bytes)
		return -EOPNOTSUPP;
	if (!f3rp70_m3io_module_window_valid(mod, &span) ||
	    span < F3RP70_M3IO_REG_MULTI_SETUP ||
	    !f3rp70_m3io_module_region_valid(mod->address, span,
					     mod->mode_offset,
					     mod->mode_bytes,
					     F3RP70_BUS_WORD_BYTES))
		return -EINVAL;

	if (caps) {
		*caps = (struct f3rp70_m3io_module_caps) {
			.mode_words = mod->mode_bytes / F3RP70_BUS_WORD_BYTES,
			.prepared = mod->prepared != 0,
		};
	}
	return 0;
}

int f3rp70_m3io_module_validate_register(const struct f3rp70_bus_module_info *mod,
					 unsigned int width,
					 struct f3rp70_m3io_module_caps *caps)
{
	unsigned int span;

	if (!mod || (width != 1 && width != 2 && width != 4))
		return -EINVAL;
	if (!mod->type || !mod->name)
		return -ENODEV;
	if ((mod->type & F3RP70_M3IO_TYPE_CLASS_MASK) || !mod->register_bytes)
		return -EOPNOTSUPP;
	if (!f3rp70_m3io_module_window_valid(mod, &span) ||
	    span < F3RP70_M3IO_REG_MULTI_SETUP ||
	    ((mod->address + mod->register_offset) & (width - 1U)) ||
	    mod->register_offset > span ||
	    mod->register_bytes - 1U > span - mod->register_offset)
		return -EINVAL;

	if (caps) {
		*caps = (struct f3rp70_m3io_module_caps) {
			.register_bytes = mod->register_bytes,
			.prepared = mod->prepared != 0,
		};
	}
	return 0;
}

int f3rp70_m3io_module_validate_irq(const struct f3rp70_bus_module_info *mod,
				    struct f3rp70_m3io_module_caps *caps)
{
	unsigned int bytes, span;

	if (!mod)
		return -EINVAL;
	if (!mod->type || !mod->name)
		return -ENODEV;
	/* Match 4.14 m3ioInterrupt(): gate on mdtyp2 & TYP_INTR (exclude CPU/EXTR). */
	if ((mod->type & F3RP70_M3IO_TYPE_CLASS_MASK) ||
	    !(mod->subtype & F3RP70_M3IO_SUBTYPE_INTERRUPT))
		return -EOPNOTSUPP;

	bytes = mod->status_bytes;
	if (!bytes || bytes != mod->mask_bytes || (bytes & 1))
		return -EINVAL;
	if (bytes > F3RP70_BUS_IRQ_MASK_WORDS * F3RP70_BUS_WORD_BYTES)
		return -EOPNOTSUPP;
	if (!f3rp70_m3io_module_window_valid(mod, &span) ||
	    span < F3RP70_M3IO_REG_MULTI_SETUP ||
	    !f3rp70_m3io_module_region_valid(mod->address, span,
					     mod->status_offset, bytes,
					     F3RP70_BUS_WORD_BYTES) ||
	    !f3rp70_m3io_module_region_valid(mod->address, span,
					     mod->mask_offset, bytes,
					     F3RP70_BUS_WORD_BYTES))
		return -EINVAL;

	if (caps) {
		*caps = (struct f3rp70_m3io_module_caps) {
			.irq_words = bytes / F3RP70_BUS_WORD_BYTES,
			.prepared = mod->prepared != 0,
			.zero_ack = (mod->type & F3RP70_M3IO_TYPE_KIND_MASK) ==
				    F3RP70_M3IO_TYPE_LREG,
		};
	}
	return 0;
}

static bool f3rp70_m3io_module_dma_window_ok(const struct f3rp70_bus_module_info *mod,
					     unsigned int *span_out)
{
	if (!mod->type || !mod->name || !mod->address ||
	    (mod->type & F3RP70_M3IO_TYPE_CLASS_MASK))
		return false;
	return f3rp70_m3io_module_window_valid(mod, span_out);
}

int f3rp70_m3io_module_resolve_dma(const struct f3rp70_bus_module_info *mod,
				   u32 offset, unsigned int width,
				   unsigned int count, bool is_word_cmd,
				   u32 *io_addr_out, bool *burst_out)
{
	unsigned int span;
	u32 aligned_offset;

	if (!mod || !io_addr_out || !burst_out || !count ||
	    (width != 2U && width != 4U))
		return -EINVAL;
	if (!mod->type || !mod->name)
		return -ENODEV;
	if (mod->type & F3RP70_M3IO_TYPE_CLASS_MASK)
		return -EOPNOTSUPP;
	if (!mod->address || !f3rp70_m3io_module_window_valid(mod, &span))
		return -EINVAL;
	if (offset > span)
		return -ERANGE;

	/*
	 * Genuine Yokogawa ert3dgsd compatibility (verified on F3HA12-1R):
	 * ert3dgsd initializes M3IO_DMA_PARAM.offset to inRegOffsetAddr + 33
	 * (0x004c + 0x21 = 0x006d, an odd byte offset) and relies on legacy
	 * 4.14 setM3Dmac() doing ((mod.ioad + offset) >> 1), which silently
	 * drops bit 0 to target 0x006c (+32 bytes). Do not reject odd offsets;
	 * truncate bit 0 to match 4.14 while strictly verifying that the full
	 * transfer [aligned_offset, aligned_offset + count * width - 1] stays
	 * inside [mod->address, mod->end].
	 */
	aligned_offset = offset & ~1U;
	if (count > (span - aligned_offset + 1U) / width)
		return -ERANGE;

	*io_addr_out = mod->address + aligned_offset;
	/*
	 * BIC hardware burst DMA is supported only for 16-bit transfers to
	 * main-unit (unit == 0) slots advertising F3RP70_M3IO_TYPE_BST
	 * (extension-unit slots routed over LR bus must use non-burst).
	 */
	*burst_out = is_word_cmd && mod->unit == 0 && mod->slot != 0 &&
		     (mod->type & F3RP70_M3IO_TYPE_BST) != 0;
	return 0;
}

int f3rp70_m3io_module_match_dma_addr(const struct f3rp70_bus_module_info *mods,
				      unsigned int mod_count, u32 raw_io_addr,
				      unsigned int width, unsigned int count,
				      u32 *io_addr_out)
{
	unsigned int i;
	u32 aligned_io;

	if (!mods || !mod_count || !io_addr_out || !count ||
	    (width != 2U && width != 4U))
		return -EINVAL;

	/* Match 4.14 setM3Dmac() word-address truncation (raw_io_addr >> 1). */
	aligned_io = raw_io_addr & ~1U;
	if (!aligned_io)
		return -ERANGE;

	for (i = 0; i < mod_count; i++) {
		unsigned int span;
		u32 offset;

		if (!f3rp70_m3io_module_dma_window_ok(&mods[i], &span))
			continue;
		if (aligned_io < mods[i].address || aligned_io > mods[i].end)
			continue;
		offset = aligned_io - mods[i].address;
		if (count <= (span - offset + 1U) / width) {
			*io_addr_out = aligned_io;
			return 0;
		}
	}
	return -ERANGE;
}
