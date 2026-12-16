// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2014-2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

#include <linux/errno.h>

#include "f3rp70_m3io_internal.h"

int __f3rp70_m3io_access_read_mod(struct f3rp70_m3io *io, unsigned int unit,
				  unsigned int slot,
				  struct f3rp70_bus_module_info *mod)
{
	if (unit >= F3RP70_BUS_UNITS)
		return -F3RP70_M3IO_ERR_BAD_UNIT;
	if (!slot || slot > F3RP70_BUS_SLOTS)
		return -F3RP70_M3IO_ERR_BAD_SLOT;
	return f3rp70_bus_read_modules(io->bus, unit, slot, 1, mod);
}

int __f3rp70_m3io_access_prepare_module(struct f3rp70_m3io *io,
					unsigned int unit, unsigned int slot,
					const struct f3rp70_bus_module_info *mod)
{
	struct f3rp70_bus_system sys;
	struct f3rp70_bus_io_addr addr = {
		.space = F3RP70_BUS_SPACE_REGISTER,
		.bank = F3RP70_BUS_BIC_BANK_TASK,
		.width = F3RP70_M3IO_BYTE_BYTES,
		.unit = unit,
		.slot = slot,
	};
	u8 val;
	int ret;

	if (mod->prepared)
		return 0;

	ret = f3rp70_bus_get_system(io->bus, &sys);
	if (ret)
		return ret;
	if (!sys.cpuno || sys.cpuno > F3RP70_BUS_CPU_SLOTS)
		return -EINVAL;

	addr.offset = F3RP70_M3IO_REG_CPU_SETUP + sys.cpuno - 1;
	val = F3RP70_M3IO_CPU_SETUP_VAL;
	ret = f3rp70_bus_io_write(io->bus, &addr, &val, 1);
	if (ret)
		return ret;

	addr.offset = F3RP70_M3IO_REG_MULTI_SETUP;
	val = sys.cpumlt >= 2 ? F3RP70_M3IO_MULTI_CPU_VAL :
				F3RP70_M3IO_SINGLE_CPU_VAL;
	ret = f3rp70_bus_io_write(io->bus, &addr, &val, 1);
	if (ret)
		return ret;

	return f3rp70_bus_mark_module_prepared(io->bus, unit, slot);
}

static u32 f3rp70_m3io_access_pack_output_pair(u16 data, u16 mask)
{
	return ((u32)mask << F3RP70_M3IO_WORD_BITS) | (u32)(data & mask);
}

/*
 * Map pure module-capability validation errors to legacy 4.14 m3io codes so
 * empty/unsupported slots never collide with handle-unpublished -ENODEV.
 */
int __f3rp70_m3io_access_map_validate_err(int ret)
{
	if (ret == -ENODEV)
		return -F3RP70_M3IO_ERR_NO_MODULE;
	if (ret == -EOPNOTSUPP)
		return -F3RP70_M3IO_ERR_INVALID_MODULE;
	return ret;
}

int __f3rp70_m3io_access_read_input(struct f3rp70_m3io *io, unsigned int unit,
				    unsigned int slot, unsigned int first,
				    unsigned int words, unsigned int max_words,
				    bool point, u16 *out)
{
	struct f3rp70_bus_module_info mod;
	struct f3rp70_m3io_module_caps caps;
	struct f3rp70_bus_io_addr addr = {
		.space = F3RP70_BUS_SPACE_MEMORY,
		.bank = F3RP70_BUS_BIC_BANK_TASK,
		.width = F3RP70_M3IO_DWORD_BYTES,
		.unit = unit,
		.slot = slot,
	};
	bool have_dword = false;
	unsigned int i, cached_dword = 0;
	u32 raw = 0;
	int ret;

	ret = __f3rp70_m3io_access_read_mod(io, unit, slot, &mod);
	if (ret)
		return ret;
	ret = f3rp70_m3io_module_validate_input(&mod, &caps);
	if (ret)
		return __f3rp70_m3io_access_map_validate_err(ret);
	if (!first || !words)
		return -F3RP70_M3IO_ERR_BAD_PARAM;

	if (point) {
		if (first > caps.input_words * F3RP70_M3IO_WORD_BITS)
			return -F3RP70_M3IO_ERR_BAD_PARAM;
		ret = __f3rp70_m3io_access_prepare_module(io, unit, slot, &mod);
		if (ret)
			return ret;
		addr.offset = mod.input_offset +
			      ((first - 1) / F3RP70_M3IO_DWORD_BITS) *
			      F3RP70_M3IO_DWORD_BYTES;
		ret = f3rp70_bus_io_read(io->bus, &addr, &raw, 1);
		if (ret)
			return ret;
		*out = (u16)((raw >> ((first - 1) % F3RP70_M3IO_DWORD_BITS)) &
			     1U);
		return 0;
	}

	if (words > max_words || words > caps.input_words ||
	    first - 1 > caps.input_words - words)
		return -F3RP70_M3IO_ERR_BAD_PARAM;

	ret = __f3rp70_m3io_access_prepare_module(io, unit, slot, &mod);
	if (ret)
		return ret;

	for (i = 0; i < words; i++) {
		unsigned int word_idx = first - 1 + i;
		unsigned int dword_idx = word_idx / 2U;

		if (!have_dword || dword_idx != cached_dword) {
			addr.offset = mod.input_offset +
				      dword_idx * F3RP70_M3IO_DWORD_BYTES;
			ret = f3rp70_bus_io_read(io->bus, &addr, &raw, 1);
			if (ret)
				return ret;
			cached_dword = dword_idx;
			have_dword = true;
		}
		out[i] = (u16)((raw >> ((word_idx & 1U) *
					F3RP70_M3IO_WORD_BITS)) & 0xffffU);
	}
	return 0;
}

int __f3rp70_m3io_access_read_output(struct f3rp70_m3io *io, unsigned int unit,
				     unsigned int slot, unsigned int position,
				     unsigned int words, u16 *out)
{
	struct f3rp70_bus_module_info mod;
	struct f3rp70_m3io_module_caps caps;
	struct f3rp70_bus_io_addr addr = {
		.space = F3RP70_BUS_SPACE_MEMORY,
		.bank = F3RP70_BUS_BIC_BANK_TASK,
		.width = F3RP70_M3IO_OUTPUT_STRIDE,
		.unit = unit,
		.slot = slot,
	};
	unsigned int i;
	u32 raw = 0;
	int ret;

	ret = __f3rp70_m3io_access_read_mod(io, unit, slot, &mod);
	if (ret)
		return ret;
	ret = f3rp70_m3io_module_validate_output(&mod, &caps);
	if (ret)
		return __f3rp70_m3io_access_map_validate_err(ret);
	if (!position || !words || words > caps.output_words ||
	    position - 1 > caps.output_words - words)
		return -F3RP70_M3IO_ERR_BAD_PARAM;

	ret = __f3rp70_m3io_access_prepare_module(io, unit, slot, &mod);
	if (ret)
		return ret;

	for (i = 0; i < words; i++) {
		addr.offset = mod.output_offset +
			      (position - 1 + i) * F3RP70_M3IO_OUTPUT_STRIDE;
		ret = f3rp70_bus_io_read(io->bus, &addr, &raw, 1);
		if (ret)
			return ret;
		out[i] = (u16)(raw & 0xffffU);
	}
	return 0;
}

int __f3rp70_m3io_access_write_output(struct f3rp70_m3io *io, unsigned int unit,
				      unsigned int slot, unsigned int position,
				      unsigned int words, const u16 *data,
				      const u16 *mask)
{
	struct f3rp70_bus_module_info mod;
	struct f3rp70_m3io_module_caps caps;
	struct f3rp70_bus_io_addr addr = {
		.space = F3RP70_BUS_SPACE_MEMORY,
		.bank = F3RP70_BUS_BIC_BANK_TASK,
		.width = F3RP70_M3IO_OUTPUT_STRIDE,
		.unit = unit,
		.slot = slot,
	};
	unsigned int i;
	int ret;

	ret = __f3rp70_m3io_access_read_mod(io, unit, slot, &mod);
	if (ret)
		return ret;
	ret = f3rp70_m3io_module_validate_output(&mod, &caps);
	if (ret)
		return __f3rp70_m3io_access_map_validate_err(ret);
	if (!position || !words || words > caps.output_words ||
	    position - 1 > caps.output_words - words)
		return -F3RP70_M3IO_ERR_BAD_PARAM;

	ret = __f3rp70_m3io_access_prepare_module(io, unit, slot, &mod);
	if (ret)
		return ret;

	for (i = 0; i < words; i++) {
		u32 pair = f3rp70_m3io_access_pack_output_pair(data[i],
							       mask[i]);

		addr.offset = mod.output_offset +
			      (position - 1 + i) * F3RP70_M3IO_OUTPUT_STRIDE;
		ret = f3rp70_bus_io_update_masked32(io->bus, &addr, &pair, 1);
		if (ret)
			return ret;
	}
	return 0;
}

int __f3rp70_m3io_access_write_output_point(struct f3rp70_m3io *io,
					    unsigned int unit,
					    unsigned int slot,
					    unsigned int position, u16 data)
{
	struct f3rp70_bus_module_info mod;
	struct f3rp70_m3io_module_caps caps;
	struct f3rp70_bus_io_addr addr = {
		.space = F3RP70_BUS_SPACE_MEMORY,
		.bank = F3RP70_BUS_BIC_BANK_TASK,
		.width = F3RP70_M3IO_OUTPUT_STRIDE,
		.unit = unit,
		.slot = slot,
	};
	unsigned int word_idx, bit;
	u16 mask, val;
	u32 pair;
	int ret;

	ret = __f3rp70_m3io_access_read_mod(io, unit, slot, &mod);
	if (ret)
		return ret;
	ret = f3rp70_m3io_module_validate_output(&mod, &caps);
	if (ret)
		return __f3rp70_m3io_access_map_validate_err(ret);
	if (!position || position > caps.output_words * F3RP70_M3IO_WORD_BITS)
		return -F3RP70_M3IO_ERR_BAD_PARAM;

	ret = __f3rp70_m3io_access_prepare_module(io, unit, slot, &mod);
	if (ret)
		return ret;

	word_idx = (position - 1) / F3RP70_M3IO_WORD_BITS;
	bit = (position - 1) % F3RP70_M3IO_WORD_BITS;
	mask = (u16)(1U << bit);
	val = data ? mask : 0;
	addr.offset = mod.output_offset + word_idx * F3RP70_M3IO_OUTPUT_STRIDE;
	pair = f3rp70_m3io_access_pack_output_pair(val, mask);
	return f3rp70_bus_io_update_masked32(io->bus, &addr, &pair, 1);
}

int __f3rp70_m3io_access_read_mode(struct f3rp70_m3io *io, unsigned int unit,
				   unsigned int slot, unsigned int first,
				   unsigned int words, unsigned int max_words,
				   u16 *out)
{
	struct f3rp70_bus_module_info mod;
	struct f3rp70_m3io_module_caps caps;
	struct f3rp70_bus_io_addr addr = {
		.space = F3RP70_BUS_SPACE_MEMORY,
		.bank = F3RP70_BUS_BIC_BANK_TASK,
		.width = F3RP70_BUS_WORD_BYTES,
		.unit = unit,
		.slot = slot,
	};
	unsigned int i;
	int ret;

	ret = __f3rp70_m3io_access_read_mod(io, unit, slot, &mod);
	if (ret)
		return ret;
	ret = f3rp70_m3io_module_validate_mode(&mod, &caps);
	if (ret)
		return __f3rp70_m3io_access_map_validate_err(ret);
	if (!first || !words || words > max_words || words > caps.mode_words ||
	    first - 1 > caps.mode_words - words)
		return -F3RP70_M3IO_ERR_BAD_PARAM;

	ret = __f3rp70_m3io_access_prepare_module(io, unit, slot, &mod);
	if (ret)
		return ret;

	for (i = 0; i < words; i++) {
		addr.offset = mod.mode_offset +
			      (first - 1 + i) * F3RP70_BUS_WORD_BYTES;
		ret = f3rp70_bus_io_read(io->bus, &addr, &out[i], 1);
		if (ret)
			return ret;
	}
	return 0;
}

int __f3rp70_m3io_access_write_mode(struct f3rp70_m3io *io, unsigned int unit,
				    unsigned int slot, unsigned int first,
				    unsigned int words, unsigned int max_words,
				    const u16 *data)
{
	struct f3rp70_bus_module_info mod;
	struct f3rp70_m3io_module_caps caps;
	struct f3rp70_bus_io_addr addr = {
		.space = F3RP70_BUS_SPACE_MEMORY,
		.bank = F3RP70_BUS_BIC_BANK_TASK,
		.width = F3RP70_BUS_WORD_BYTES,
		.unit = unit,
		.slot = slot,
	};
	unsigned int i;
	int ret;

	ret = __f3rp70_m3io_access_read_mod(io, unit, slot, &mod);
	if (ret)
		return ret;
	ret = f3rp70_m3io_module_validate_mode(&mod, &caps);
	if (ret)
		return __f3rp70_m3io_access_map_validate_err(ret);
	if (!first || !words || words > max_words || words > caps.mode_words ||
	    first - 1 > caps.mode_words - words)
		return -F3RP70_M3IO_ERR_BAD_PARAM;

	ret = __f3rp70_m3io_access_prepare_module(io, unit, slot, &mod);
	if (ret)
		return ret;

	for (i = 0; i < words; i++) {
		addr.offset = mod.mode_offset +
			      (first - 1 + i) * F3RP70_BUS_WORD_BYTES;
		ret = f3rp70_bus_io_write(io->bus, &addr, &data[i], 1);
		if (ret)
			return ret;
	}
	return 0;
}

int __f3rp70_m3io_access_check_register(struct f3rp70_m3io *io,
					unsigned int unit, unsigned int slot,
					unsigned int width, unsigned int first,
					unsigned int count, bool buf_ok,
					struct f3rp70_bus_module_info *mod)
{
	struct f3rp70_m3io_module_caps caps;
	unsigned int max_count;
	int ret;

	ret = __f3rp70_m3io_access_read_mod(io, unit, slot, mod);
	if (ret)
		return ret;
	if (!mod->name)
		return -F3RP70_M3IO_ERR_NO_MODULE;
	if (!buf_ok)
		return -F3RP70_M3IO_ERR_BAD_PARAM;

	ret = f3rp70_m3io_module_validate_register(mod, width, &caps);
	if (ret == -ENODEV)
		return -F3RP70_M3IO_ERR_NO_MODULE;
	if (ret == -EOPNOTSUPP)
		return -F3RP70_M3IO_ERR_INVALID_MODULE;
	if (ret)
		return ret;

	max_count = caps.register_bytes / width;
	if (!first || !count || count > max_count ||
	    first - 1 > max_count - count)
		return -F3RP70_M3IO_ERR_BAD_PARAM;

	return 0;
}

static int f3rp70_m3io_access_reg_xfer(struct f3rp70_m3io *io,
				       const struct f3rp70_bus_module_info *mod,
				       unsigned int width, unsigned int first,
				       unsigned int count, void *read_buf,
				       const void *write_buf)
{
	struct f3rp70_bus_io_addr addr = {
		.space = F3RP70_BUS_SPACE_MEMORY,
		.bank = F3RP70_BUS_BIC_BANK_TASK,
		.width = width,
		.unit = mod->unit,
		.slot = mod->slot,
	};
	unsigned int offset = 0;
	u8 *rptr = read_buf;
	const u8 *wptr = write_buf;
	int ret;

	ret = __f3rp70_m3io_access_prepare_module(io, mod->unit, mod->slot,
						  mod);
	if (ret)
		return ret;

	while (offset < count) {
		unsigned int step = count - offset;

		if (step > F3RP70_BUS_IO_MAX_WORDS)
			step = F3RP70_BUS_IO_MAX_WORDS;
		addr.offset = mod->register_offset +
			      (first - 1 + offset) * width;
		if (wptr)
			ret = f3rp70_bus_io_write(io->bus, &addr,
						  wptr + offset * width, step);
		else
			ret = f3rp70_bus_io_read(io->bus, &addr,
						 rptr + offset * width, step);
		if (ret)
			return ret;
		offset += step;
	}
	return 0;
}

int __f3rp70_m3io_access_transfer_register(struct f3rp70_m3io *io,
					   const struct f3rp70_bus_module_info *mod,
					   unsigned int width,
					   unsigned int first,
					   unsigned int count, bool is_write,
					   void *buf)
{
	return f3rp70_m3io_access_reg_xfer(io, mod, width, first, count,
					   is_write ? NULL : buf,
					   is_write ? buf : NULL);
}

int __f3rp70_m3io_access_read_register(struct f3rp70_m3io *io,
				       unsigned int unit, unsigned int slot,
				       unsigned int width, unsigned int first,
				       unsigned int count, void *buf)
{
	struct f3rp70_bus_module_info mod;
	int ret;

	ret = __f3rp70_m3io_access_check_register(io, unit, slot, width,
						  first, count, !!buf,
						  &mod);
	if (ret)
		return ret;
	return f3rp70_m3io_access_reg_xfer(io, &mod, width, first, count,
					   buf, NULL);
}

int __f3rp70_m3io_access_write_register(struct f3rp70_m3io *io,
					unsigned int unit, unsigned int slot,
					unsigned int width, unsigned int first,
					unsigned int count, const void *buf)
{
	struct f3rp70_bus_module_info mod;
	int ret;

	ret = __f3rp70_m3io_access_check_register(io, unit, slot, width,
						  first, count, !!buf,
						  &mod);
	if (ret)
		return ret;
	return f3rp70_m3io_access_reg_xfer(io, &mod, width, first, count,
					   NULL, buf);
}
