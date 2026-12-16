// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2014-2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

#ifdef __KERNEL__
#include <linux/errno.h>
#include <linux/string.h>
#include <linux/types.h>
#include <asm/barrier.h>
#include <asm/processor.h>
#else
#include <errno.h>
#include <stdatomic.h>
#include <string.h>
#endif

#include "f3rp70_bus_access.h"

int f3rp70_bus_access_bic_wait(const struct f3rp70_bus_mmio_ops *ops,
			       unsigned int bank)
{
	unsigned int status_off = F3RP70_BUS_BIC_STATUS +
				  bank * F3RP70_BUS_BIC_BANK_STRIDE;
	unsigned int poll;

	for (poll = 0; poll < F3RP70_BUS_BIC_WAIT_MAX_POLLS; poll++) {
		if (!(f3rp70_bus_access_bic_read8(ops, status_off) &
		      F3RP70_BUS_BIC_BUSY))
			return 0;
#ifdef __KERNEL__
		cpu_relax();
#else
		atomic_signal_fence(memory_order_seq_cst);
#endif
	}
	return -ETIMEDOUT;
}

int f3rp70_bus_access_bank_error(const struct f3rp70_bus_mmio_ops *ops,
				 unsigned int bank)
{
	unsigned int stride = bank * F3RP70_BUS_BIC_BANK_STRIDE;
	int error;

	if (!f3rp70_bus_access_bic_read8(ops, F3RP70_BUS_BIC_STATUS + stride))
		return 0;
	error = f3rp70_bus_access_bic_read8(ops, F3RP70_BUS_BIC_ERROR + stride);
	if (bank == F3RP70_BUS_BIC_BANK_ISR)
		return error ? error : -EPROTO;

	/* One-hot cases matching legacy errcode[ioacerr1 >> 3] in f3rp7x_bus_acs.c. */
	switch (error >> F3RP70_BUS_BIC_ERR_SHIFT) {
	case F3RP70_BUS_BIC_ERR_DATA_TIMEOUT:
		return -F3RP70_BUS_ERR_DATA_TIMEOUT;
	case F3RP70_BUS_BIC_ERR_MOD_FAILURE:
		return -F3RP70_BUS_ERR_MODULE_FAILURE;
	case F3RP70_BUS_BIC_ERR_READ_PARITY:
		return -F3RP70_BUS_ERR_READ_PARITY;
	case F3RP70_BUS_BIC_ERR_BUS_RESPONSE:
		return -F3RP70_BUS_ERR_BUS_RESPONSE;
	case F3RP70_BUS_BIC_ERR_NO_RESPONSE:
		return -F3RP70_BUS_ERR_NO_RESPONSE;
	default:
		return -F3RP70_BUS_ERR_INTERNAL;
	}
}

static u32 f3rp70_bus_access_encode_addr(unsigned int unit, unsigned int slot,
					 u32 byte_addr)
{
	/*
	 * Logical bus address: unit [24:22], slot-1 [21:18], module offset [17:0].
	 * BIC expects swapped 16-bit halves (legacy WORDSWAP).
	 */
	u32 logical = (unit << F3RP70_BUS_ADDR_UNIT_SHIFT) |
		      ((slot - 1U) << F3RP70_BUS_ADDR_SLOT_SHIFT) |
		      (byte_addr & F3RP70_BUS_ADDRESS_MASK);

	return f3rp70_bus_access_wordswap(logical);
}

int f3rp70_bus_access_read_system(const struct f3rp70_bus_mmio_ops *ops,
				  struct f3rp70_bus_system *system)
{
	unsigned int i;
	u32 cpuno, cpumlt, self_slot;

	if (!ops || !system)
		return -EINVAL;

	cpuno = ops->read32(ops->context, F3RP70_BUS_REG_SYS,
			    F3RP70_BUS_SYS_CPUNO);
	cpumlt = ops->read32(ops->context, F3RP70_BUS_REG_SYS,
			     F3RP70_BUS_SYS_CPUMLT);
	self_slot = (ops->read8(ops->context, F3RP70_BUS_REG_BIC_LOW,
				F3RP70_BUS_BIC_SLOT) >>
		     F3RP70_BUS_BIC_SLOT_SHIFT) + 1U;

	if (cpuno < 1 || cpuno > F3RP70_BUS_CPU_SLOTS ||
	    cpumlt < 1 || cpumlt > F3RP70_BUS_CPU_SLOTS ||
	    cpuno != self_slot)
		return -EINVAL;

	system->cpuno = cpuno;
	system->cpumlt = cpumlt;
	system->self_slot = self_slot;
	for (i = 0; i < F3RP70_BUS_SYS_ID_BYTES; i++)
		system->sys_id[i] = ops->read8(ops->context, F3RP70_BUS_REG_SYS,
					       F3RP70_BUS_SYS_ID + i);
	for (i = 0; i < F3RP70_BUS_SYS_REV_BYTES; i++)
		system->sys_rev[i] = ops->read8(ops->context,
						F3RP70_BUS_REG_SYS,
						F3RP70_BUS_SYS_REV + i);
	for (i = 0; i < F3RP70_BUS_CPU_SLOTS; i++)
		system->cpuad[i] = ops->read32(ops->context, F3RP70_BUS_REG_SYS,
					       F3RP70_BUS_SYS_CPUAD +
					       i * sizeof(u32));
	return 0;
}

int f3rp70_bus_access_read_module_raw(const struct f3rp70_bus_mmio_ops *ops,
				      unsigned int unit, unsigned int slot,
				      struct f3rp70_bus_module_info *info)
{
	unsigned int off;
	void *ctx;

	if (!ops || !info || unit >= F3RP70_BUS_UNITS ||
	    !slot || slot > F3RP70_BUS_SLOTS)
		return -EINVAL;

	ctx = ops->context;
	off = f3rp70_bus_module_index(unit, slot) * F3RP70_BUS_MOD_ENTRY_SIZE;
	*info = (struct f3rp70_bus_module_info) {
		.unit = ops->read8(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_UNIT),
		.slot = ops->read8(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_SLOT),
		.cardid = ops->read16(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_CARDID),
		.type = ops->read16(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_TYPE),
		.subtype = ops->read16(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_SUBTYPE),
		.name = ops->read32(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_NAME),
		.address = ops->read32(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_ADDRESS),
		.end = ops->read32(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_END),
		.input_bytes = ops->read8(ctx, F3RP70_BUS_REG_MOD,
					  off + F3RP70_BUS_MOD_INPUT_BYTES),
		.output_bytes = ops->read8(ctx, F3RP70_BUS_REG_MOD,
					   off + F3RP70_BUS_MOD_OUTPUT_BYTES),
		.input_offset = ops->read16(ctx, F3RP70_BUS_REG_MOD,
					    off + F3RP70_BUS_MOD_INPUT_OFFSET),
		.output_offset = ops->read16(ctx, F3RP70_BUS_REG_MOD,
					     off + F3RP70_BUS_MOD_OUTPUT_OFFSET),
		.register_bytes = ops->read16(ctx, F3RP70_BUS_REG_MOD,
					      off + F3RP70_BUS_MOD_REGISTER_BYTES),
		.register_offset = ops->read16(ctx, F3RP70_BUS_REG_MOD,
					       off + F3RP70_BUS_MOD_REGISTER_OFFSET),
		.status_offset = ops->read16(ctx, F3RP70_BUS_REG_MOD,
					     off + F3RP70_BUS_MOD_STATUS_OFFSET),
		.mask_offset = ops->read16(ctx, F3RP70_BUS_REG_MOD,
					   off + F3RP70_BUS_MOD_MASK_OFFSET),
		.mode_offset = ops->read16(ctx, F3RP70_BUS_REG_MOD,
					   off + F3RP70_BUS_MOD_MODE_OFFSET),
		.mode_bytes = ops->read16(ctx, F3RP70_BUS_REG_MOD,
					  off + F3RP70_BUS_MOD_MODE_BYTES),
		.status_bytes = ops->read8(ctx, F3RP70_BUS_REG_MOD,
					   off + F3RP70_BUS_MOD_STATUS_BYTES),
		.mask_bytes = ops->read8(ctx, F3RP70_BUS_REG_MOD,
					 off + F3RP70_BUS_MOD_MASK_BYTES),
		.prepared = ops->read8(ctx, F3RP70_BUS_REG_MOD,
				       off + F3RP70_BUS_MOD_PREPARED),
		.req_coms = ops->read16(ctx, F3RP70_BUS_REG_MOD,
					off + F3RP70_BUS_MOD_REQ_COMS),
		.req_come = ops->read16(ctx, F3RP70_BUS_REG_MOD,
					off + F3RP70_BUS_MOD_REQ_COME),
		.res_coms = ops->read16(ctx, F3RP70_BUS_REG_MOD,
					off + F3RP70_BUS_MOD_RES_COMS),
		.res_come = ops->read16(ctx, F3RP70_BUS_REG_MOD,
					off + F3RP70_BUS_MOD_RES_COME),
	};
	return 0;
}

int f3rp70_bus_access_read_module(const struct f3rp70_bus_mmio_ops *ops,
				  unsigned int unit, unsigned int slot,
				  struct f3rp70_bus_module_info *info)
{
	struct f3rp70_bus_module_info raw;
	int ret;

	ret = f3rp70_bus_access_read_module_raw(ops, unit, slot, &raw);
	if (ret)
		return ret;
	if (raw.unit != unit || raw.slot != slot)
		return -EINVAL;
	*info = raw;
	return 0;
}

int f3rp70_bus_access_mark_prepared(const struct f3rp70_bus_mmio_ops *ops,
				    unsigned int unit, unsigned int slot)
{
	unsigned int off;

	if (!ops || unit >= F3RP70_BUS_UNITS ||
	    !slot || slot > F3RP70_BUS_SLOTS)
		return -EINVAL;

	off = f3rp70_bus_module_index(unit, slot) * F3RP70_BUS_MOD_ENTRY_SIZE +
	      F3RP70_BUS_MOD_PREPARED;
	ops->write8(ops->context, F3RP70_BUS_REG_MOD, off, 1);
	return 0;
}

static int f3rp70_bus_access_validate_io(const struct f3rp70_bus_mmio_ops *ops,
					 const struct f3rp70_bus_io_addr *addr,
					 unsigned int words,
					 struct f3rp70_bus_module_info *mod)
{
	unsigned int bytes;
	int ret;

	if (!ops || !addr || addr->bank > F3RP70_BUS_BIC_BANK_MAX || !words ||
	    words > F3RP70_BUS_IO_MAX_WORDS ||
	    (addr->width != 1 && addr->width != 2 && addr->width != 4) ||
	    (addr->space != F3RP70_BUS_SPACE_MEMORY &&
	     addr->space != F3RP70_BUS_SPACE_REGISTER))
		return -EINVAL;

	ret = f3rp70_bus_access_read_module(ops, addr->unit, addr->slot, mod);
	if (ret)
		return ret;

	/* mod->end is the inclusive end address of the module window. */
	bytes = words * addr->width;
	if (mod->end < mod->address || (mod->address & 1) ||
	    mod->end - mod->address > F3RP70_BUS_ADDRESS_MASK -
				      (mod->address & F3RP70_BUS_ADDRESS_MASK) ||
	    ((mod->address + addr->offset) & (addr->width - 1)) ||
	    addr->offset > mod->end - mod->address ||
	    bytes - 1 > mod->end - mod->address - addr->offset)
		return -EINVAL;

	return 0;
}

int f3rp70_bus_access_io_read(const struct f3rp70_bus_mmio_ops *ops,
			      const struct f3rp70_bus_io_addr *addr,
			      void *data, unsigned int words)
{
	struct f3rp70_bus_module_info mod;
	unsigned int i, stride, cmd;
	u8 *out = data;
	int ret;

	if (!addr || !data)
		return -EINVAL;
	if (addr->width == 1 && addr->bank == F3RP70_BUS_BIC_BANK_TASK &&
	    addr->space == F3RP70_BUS_SPACE_MEMORY) {
		cmd = F3RP70_BUS_CMD_MEM_READ8;
	} else if (addr->width == 2) {
		cmd = addr->space == F3RP70_BUS_SPACE_REGISTER ?
		      F3RP70_BUS_CMD_IO_READ16 : F3RP70_BUS_CMD_MEM_READ16;
	} else if (addr->width == 4 && addr->bank == F3RP70_BUS_BIC_BANK_TASK &&
		   addr->space == F3RP70_BUS_SPACE_MEMORY) {
		cmd = F3RP70_BUS_CMD_MEM_READ32;
	} else {
		return -EINVAL;
	}

	ret = f3rp70_bus_access_validate_io(ops, addr, words, &mod);
	if (ret)
		return ret;

	stride = addr->bank * F3RP70_BUS_BIC_BANK_STRIDE;
	ret = f3rp70_bus_access_bic_wait(ops, addr->bank);
	if (ret)
		return ret;
	for (i = 0; i < words; i++) {
		u32 encoded = f3rp70_bus_access_encode_addr(addr->unit, addr->slot,
							    mod.address + addr->offset +
							    i * addr->width);

		f3rp70_bus_access_bic_write32(ops, F3RP70_BUS_BIC_ADDRESS + stride,
					      encoded);
		f3rp70_bus_access_bic_write8(ops, F3RP70_BUS_BIC_COMMAND + stride,
					     cmd);
		ret = f3rp70_bus_access_bic_wait(ops, addr->bank);
		if (ret)
			return ret;
		ret = f3rp70_bus_access_bank_error(ops, addr->bank);
		if (ret)
			return ret;

		/* Copy via scalar temps because callers may pass 2-byte aligned buffers. */
		if (addr->width == 4) {
			u32 val32 = f3rp70_bus_access_bic_read32(ops,
								 F3RP70_BUS_BIC_DATA +
								 stride);

			memcpy(out + i * sizeof(val32), &val32, sizeof(val32));
		} else if (addr->width == 2) {
			u16 val16 = f3rp70_bus_access_bic_read16(ops,
								 F3RP70_BUS_BIC_DATA +
								 stride);

			memcpy(out + i * sizeof(val16), &val16, sizeof(val16));
		} else {
			/* Legacy 8-bit BIC reads use byte lane 1 (b_data[1]). */
			out[i] = f3rp70_bus_access_bic_read8(ops,
							     F3RP70_BUS_BIC_DATA +
							     stride +
							     F3RP70_BUS_BIC_DATA_BYTE_LANE);
		}
	}
	return 0;
}

int f3rp70_bus_access_io_write(const struct f3rp70_bus_mmio_ops *ops,
			       const struct f3rp70_bus_io_addr *addr,
			       const void *data, unsigned int words)
{
	struct f3rp70_bus_module_info mod;
	unsigned int i, stride, cmd;
	const u8 *in = data;
	int ret;

	if (!addr || !data)
		return -EINVAL;
	if (addr->width == 1 && addr->space == F3RP70_BUS_SPACE_REGISTER)
		cmd = F3RP70_BUS_CMD_IO_WRITE8;
	else if (addr->width == 1 && addr->bank == F3RP70_BUS_BIC_BANK_TASK &&
		 addr->space == F3RP70_BUS_SPACE_MEMORY)
		cmd = F3RP70_BUS_CMD_MEM_WRITE8;
	else if (addr->width == 2 && addr->space == F3RP70_BUS_SPACE_MEMORY)
		cmd = F3RP70_BUS_CMD_MEM_WRITE16;
	else if (addr->width == 4 && addr->bank == F3RP70_BUS_BIC_BANK_TASK &&
		 addr->space == F3RP70_BUS_SPACE_MEMORY)
		cmd = F3RP70_BUS_CMD_MEM_WRITE32;
	else
		return -EINVAL;

	ret = f3rp70_bus_access_validate_io(ops, addr, words, &mod);
	if (ret)
		return ret;

	stride = addr->bank * F3RP70_BUS_BIC_BANK_STRIDE;
	ret = f3rp70_bus_access_bic_wait(ops, addr->bank);
	if (ret)
		return ret;
	for (i = 0; i < words; i++) {
		u32 encoded = f3rp70_bus_access_encode_addr(addr->unit, addr->slot,
							    mod.address + addr->offset +
							    i * addr->width);

		f3rp70_bus_access_bic_write32(ops, F3RP70_BUS_BIC_ADDRESS + stride,
					      encoded);
		/* Load via scalar temps because callers may pass 2-byte aligned buffers. */
		if (addr->width == 1) {
			/* Legacy 8-bit BIC writes use byte lane 1 (b_data[1]). */
			f3rp70_bus_access_bic_write8(ops,
						     F3RP70_BUS_BIC_DATA + stride +
						     F3RP70_BUS_BIC_DATA_BYTE_LANE,
						     in[i]);
		} else if (addr->width == 2) {
			u16 val16;

			memcpy(&val16, in + i * sizeof(val16), sizeof(val16));
			f3rp70_bus_access_bic_write16(ops,
						      F3RP70_BUS_BIC_DATA + stride,
						      val16);
		} else {
			u32 val32;

			memcpy(&val32, in + i * sizeof(val32), sizeof(val32));
			f3rp70_bus_access_bic_write32(ops,
						      F3RP70_BUS_BIC_DATA + stride,
						      val32);
		}
		f3rp70_bus_access_bic_write8(ops, F3RP70_BUS_BIC_COMMAND + stride,
					     cmd);
		ret = f3rp70_bus_access_bic_wait(ops, addr->bank);
		if (ret)
			return ret;
		ret = f3rp70_bus_access_bank_error(ops, addr->bank);
		if (ret)
			return ret;
	}
	return 0;
}

int f3rp70_bus_access_io_update_masked32(const struct f3rp70_bus_mmio_ops *ops,
					 const struct f3rp70_bus_io_addr *addr,
					 const u32 *data_mask_pairs,
					 unsigned int words)
{
	struct f3rp70_bus_module_info mod;
	unsigned int i, stride = F3RP70_BUS_BIC_BANK_STRIDE;
	int ret;

	if (!addr || !data_mask_pairs ||
	    addr->bank != F3RP70_BUS_BIC_BANK_TASK ||
	    addr->width != 4 || addr->space != F3RP70_BUS_SPACE_MEMORY)
		return -EINVAL;

	ret = f3rp70_bus_access_validate_io(ops, addr, words, &mod);
	if (ret)
		return ret;

	ret = f3rp70_bus_access_bic_wait(ops, F3RP70_BUS_BIC_BANK_TASK);
	if (ret)
		return ret;
	for (i = 0; i < words; i++) {
		u32 encoded = f3rp70_bus_access_encode_addr(addr->unit, addr->slot,
							    mod.address + addr->offset +
							    i * 4);
		u32 value = data_mask_pairs[i];
		u32 mask = value >> 16;
		u32 current_val, merged;

		f3rp70_bus_access_bic_write32(ops, F3RP70_BUS_BIC_ADDRESS + stride,
					      encoded);
		f3rp70_bus_access_bic_write8(ops, F3RP70_BUS_BIC_COMMAND + stride,
					     F3RP70_BUS_CMD_MEM_READ32);
		ret = f3rp70_bus_access_bic_wait(ops, F3RP70_BUS_BIC_BANK_TASK);
		if (ret)
			return ret;
		ret = f3rp70_bus_access_bank_error(ops,
						   F3RP70_BUS_BIC_BANK_TASK);
		if (ret)
			return ret;

		current_val = f3rp70_bus_access_bic_read32(ops,
							   F3RP70_BUS_BIC_DATA +
							   stride);
		/*
		 * Hardware masked-output registers take the write-enable mask
		 * in bits [31:16] and the merged 16-bit output in bits [15:0].
		 */
		merged = ((current_val & 0xffffU) & ~mask) |
			 (value & mask) | (mask << 16);

		f3rp70_bus_access_bic_write32(ops, F3RP70_BUS_BIC_ADDRESS + stride,
					      encoded);
		f3rp70_bus_access_bic_write32(ops, F3RP70_BUS_BIC_DATA + stride,
					      merged);
		f3rp70_bus_access_bic_write8(ops, F3RP70_BUS_BIC_COMMAND + stride,
					     F3RP70_BUS_CMD_MEM_WRITE32);
		ret = f3rp70_bus_access_bic_wait(ops, F3RP70_BUS_BIC_BANK_TASK);
		if (ret)
			return ret;
		ret = f3rp70_bus_access_bank_error(ops,
						   F3RP70_BUS_BIC_BANK_TASK);
		if (ret)
			return ret;
	}
	return 0;
}

static int f3rp70_bus_access_ras_offset(enum f3rp70_bus_ras_source source,
					bool status, unsigned int *offset)
{
	switch (source) {
	case F3RP70_BUS_RAS_POWER:
		*offset = status ? F3RP70_BUS_BIC_POWER_STATUS :
				   F3RP70_BUS_BIC_POWER_CONTROL;
		return 0;
	case F3RP70_BUS_RAS_LINE:
		*offset = status ? F3RP70_BUS_BIC_LINE_STATUS :
				   F3RP70_BUS_BIC_LINE_CONTROL;
		return 0;
	default:
		return -EINVAL;
	}
}

int f3rp70_bus_access_ras_read_control(const struct f3rp70_bus_mmio_ops *ops,
				       enum f3rp70_bus_ras_source source,
				       u8 *value)
{
	unsigned int offset;
	int ret;

	if (!ops || !value)
		return -EINVAL;
	ret = f3rp70_bus_access_ras_offset(source, false, &offset);
	if (ret)
		return ret;
	*value = ops->read8(ops->context, F3RP70_BUS_REG_BIC_LOW, offset);
	return 0;
}

int f3rp70_bus_access_ras_write_control(const struct f3rp70_bus_mmio_ops *ops,
					enum f3rp70_bus_ras_source source,
					u8 value)
{
	unsigned int offset;
	int ret;

	if (!ops)
		return -EINVAL;
	ret = f3rp70_bus_access_ras_offset(source, false, &offset);
	if (ret)
		return ret;
	ops->write8(ops->context, F3RP70_BUS_REG_BIC_LOW, offset, value);
	return 0;
}

int f3rp70_bus_access_ras_read_status(const struct f3rp70_bus_mmio_ops *ops,
				      enum f3rp70_bus_ras_source source,
				      u8 *value)
{
	unsigned int offset;
	int ret;

	if (!ops || !value)
		return -EINVAL;
	ret = f3rp70_bus_access_ras_offset(source, true, &offset);
	if (ret)
		return ret;
	*value = ops->read8(ops->context, F3RP70_BUS_REG_BIC_LOW, offset);
	return 0;
}

int f3rp70_bus_access_ras_write_status(const struct f3rp70_bus_mmio_ops *ops,
				       enum f3rp70_bus_ras_source source,
				       u8 value)
{
	unsigned int offset;
	int ret;

	if (!ops)
		return -EINVAL;
	ret = f3rp70_bus_access_ras_offset(source, true, &offset);
	if (ret)
		return ret;
	ops->write8(ops->context, F3RP70_BUS_REG_BIC_LOW, offset, value);
	return 0;
}

int f3rp70_bus_access_ras_read_alarm_control(const struct f3rp70_bus_mmio_ops *ops,
					     u32 *value)
{
	if (!ops || !value)
		return -EINVAL;
	*value = ops->read32(ops->context, F3RP70_BUS_REG_PL_ICR,
			     F3RP70_BUS_PL_ICR_ALARM_CONTROL);
	return 0;
}

int f3rp70_bus_access_ras_write_alarm_control(const struct f3rp70_bus_mmio_ops *ops,
					      u32 value)
{
	if (!ops)
		return -EINVAL;
	ops->write32(ops->context, F3RP70_BUS_REG_PL_ICR,
		     F3RP70_BUS_PL_ICR_ALARM_CONTROL, value);
	return 0;
}

int f3rp70_bus_access_ras_read_alarm_status(const struct f3rp70_bus_mmio_ops *ops,
					    u32 *value)
{
	if (!ops || !value)
		return -EINVAL;
	*value = ops->read32(ops->context, F3RP70_BUS_REG_PL_ICR,
			     F3RP70_BUS_PL_ICR_ALARM_STATUS);
	return 0;
}

int f3rp70_bus_access_ras_write_alarm_status(const struct f3rp70_bus_mmio_ops *ops,
					     u32 value)
{
	if (!ops)
		return -EINVAL;
	ops->write32(ops->context, F3RP70_BUS_REG_PL_ICR,
		     F3RP70_BUS_PL_ICR_ALARM_STATUS, value);
	return 0;
}

static int f3rp70_bus_access_broadcast_write16(const struct f3rp70_bus_mmio_ops *ops,
					       u16 data)
{
	unsigned int stride = F3RP70_BUS_BIC_BANK_STRIDE;
	int ret;

	/*
	 * Match 4.14 SuIobreset()/SuIocfail(): issue BIC bank 1 broadcast
	 * write, wait for completion, then flush the bus cycle with a 1-word
	 * dummy read at address 0.
	 */
	ret = f3rp70_bus_access_bic_wait(ops, F3RP70_BUS_BIC_BANK_TASK);
	if (ret)
		return ret;
	f3rp70_bus_access_bic_write32(ops, F3RP70_BUS_BIC_ADDRESS + stride, 0U);
	f3rp70_bus_access_bic_write16(ops, F3RP70_BUS_BIC_DATA + stride, data);
	f3rp70_bus_access_bic_write8(ops, F3RP70_BUS_BIC_COMMAND + stride,
				     F3RP70_BUS_CMD_BROADCAST_WRITE);
	ret = f3rp70_bus_access_bic_wait(ops, F3RP70_BUS_BIC_BANK_TASK);
	if (ret)
		return ret;
	f3rp70_bus_access_bic_write32(ops, F3RP70_BUS_BIC_ADDRESS + stride, 0U);
	f3rp70_bus_access_bic_write8(ops, F3RP70_BUS_BIC_COMMAND + stride,
				     F3RP70_BUS_CMD_MEM_READ16);
	ret = f3rp70_bus_access_bic_wait(ops, F3RP70_BUS_BIC_BANK_TASK);
	if (ret)
		return ret;
	(void)f3rp70_bus_access_bic_read16(ops, F3RP70_BUS_BIC_DATA + stride);
	return 0;
}

int f3rp70_bus_access_ras_reset(const struct f3rp70_bus_mmio_ops *ops)
{
	int ret;

	if (!ops)
		return -EINVAL;

	/* Clear CMI startup flag in COM. */
	ops->write32(ops->context, F3RP70_BUS_REG_COM,
		     F3RP70_BUS_CPU_CMI_BASE + F3RP70_BUS_CPU_CMI_STARTUP, 0U);

	ret = f3rp70_bus_access_broadcast_write16(ops,
						  F3RP70_BUS_BIC_BROADCAST_RESET);
	if (ret)
		return ret;
	f3rp70_bus_access_bic_write8(ops, F3RP70_BUS_BIC_CRSTF,
				     F3RP70_BUS_BIC_CRSTF_RESET);
	return 0;
}

int f3rp70_bus_access_ras_read_cpu_status(const struct f3rp70_bus_mmio_ops *ops,
					  unsigned int target_slot, u8 *status)
{
	unsigned int stride = F3RP70_BUS_BIC_BANK_STRIDE;
	u32 addr;
	int ret;

	if (!ops || !status || !target_slot ||
	    target_slot > F3RP70_BUS_CPU_SLOTS)
		return -EINVAL;

	ret = f3rp70_bus_access_bic_wait(ops, F3RP70_BUS_BIC_BANK_TASK);
	if (ret)
		return ret;
	addr = (target_slot - 1U) * F3RP70_BUS_BIC_CPU_FAIL_STEP +
	       F3RP70_BUS_BIC_CPU_FAIL_OFF;
	f3rp70_bus_access_bic_write32(ops, F3RP70_BUS_BIC_ADDRESS + stride,
				      f3rp70_bus_access_wordswap(addr));
	f3rp70_bus_access_bic_write8(ops, F3RP70_BUS_BIC_COMMAND + stride,
				     F3RP70_BUS_CMD_IO_READ8);
	ret = f3rp70_bus_access_bic_wait(ops, F3RP70_BUS_BIC_BANK_TASK);
	if (ret)
		return ret;
	ret = f3rp70_bus_access_bank_error(ops, F3RP70_BUS_BIC_BANK_TASK);
	if (ret)
		return ret;
	*status = f3rp70_bus_access_bic_read8(ops, F3RP70_BUS_BIC_DATA + stride +
						   F3RP70_BUS_BIC_DATA_BYTE_LANE);
	return 0;
}

int f3rp70_bus_access_ras_send_cpu_fail(const struct f3rp70_bus_mmio_ops *ops,
					unsigned int target_slot)
{
	if (!ops || !target_slot || target_slot > F3RP70_BUS_CPU_SLOTS)
		return -EINVAL;
	return f3rp70_bus_access_broadcast_write16(ops,
						   F3RP70_BUS_BIC_BROADCAST_CFAIL |
						   (u16)(target_slot - 1U));
}

int f3rp70_bus_access_ras_assert_system_fail(const struct f3rp70_bus_mmio_ops *ops)
{
	if (!ops)
		return -EINVAL;
	f3rp70_bus_access_bic_write8(ops, F3RP70_BUS_BIC_SYSFCTL,
				     F3RP70_BUS_BIC_SYSFCTL_FAIL);
	return 0;
}

int f3rp70_bus_access_ras_read_lr_status(const struct f3rp70_bus_mmio_ops *ops,
					 unsigned int slot, u32 *status)
{
	struct f3rp70_bus_module_info mod;
	struct f3rp70_bus_io_addr addr = {
		.space = F3RP70_BUS_SPACE_MEMORY,
		.bank = F3RP70_BUS_BIC_BANK_TASK,
		.width = sizeof(u32),
		.unit = 0,
		.slot = slot,
		.offset = F3RP70_BUS_LR_STATUS_OFFSET,
	};
	u32 raw = 0;
	int ret;

	if (!ops || !status || !slot || slot > F3RP70_BUS_SLOTS)
		return -EINVAL;

	ret = f3rp70_bus_access_read_module(ops, 0, slot, &mod);
	if (ret)
		return ret;
	if (mod.type != F3RP70_BUS_MOD_TYPE_EXTR)
		return -EOPNOTSUPP;

	ret = f3rp70_bus_access_io_read(ops, &addr, &raw, 1);
	if (ret)
		return ret;

	/* Match 4.14 m3ras_check_LR(): WORDSWAP(SuIordl(mod.ioad + 0x40)). */
	*status = f3rp70_bus_access_wordswap(raw);
	return 0;
}

void f3rp70_bus_access_wdt_start(const struct f3rp70_bus_mmio_ops *ops,
				 bool reset_on_timeout)
{
	u8 ctrl = F3RP70_BUS_BIC_WDT_CTL_RUN |
		  (reset_on_timeout ? F3RP70_BUS_BIC_WDT_CTL_RST : 0U);

	if (!ops)
		return;
	ops->write8(ops->context, F3RP70_BUS_REG_BIC_LOW,
		    F3RP70_BUS_BIC_WDT_CONTROL, ctrl);
}

void f3rp70_bus_access_wdt_stop(const struct f3rp70_bus_mmio_ops *ops)
{
	if (!ops)
		return;
	ops->write8(ops->context, F3RP70_BUS_REG_BIC_LOW,
		    F3RP70_BUS_BIC_WDT_CONTROL, F3RP70_BUS_BIC_WDT_CTL_CLR);
}

void f3rp70_bus_access_wdt_kick(const struct f3rp70_bus_mmio_ops *ops)
{
	if (!ops)
		return;
	ops->write8(ops->context, F3RP70_BUS_REG_BIC_LOW,
		    F3RP70_BUS_BIC_WDT_RESET, 0U);
}
