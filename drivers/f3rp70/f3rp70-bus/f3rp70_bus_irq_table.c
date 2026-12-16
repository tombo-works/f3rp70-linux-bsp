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

#include "f3rp70_bus_irq_table.h"

int f3rp70_bus_irq_table_init(const struct f3rp70_bus_mmio_ops *ops,
			      unsigned int self_slot)
{
	unsigned int unit, slot;
	void *ctx;

	if (!ops || self_slot < 1 || self_slot > F3RP70_BUS_CPU_SLOTS)
		return -EINVAL;

	/*
	 * Match 4.14 createIpb(): clear any stale warm-boot contents and
	 * initialize all 128 slot descriptors with QID = -1 (unset).
	 */
	f3rp70_bus_irq_table_clear(ops);
	ctx = ops->context;
	for (unit = 0; unit < F3RP70_BUS_UNITS; unit++) {
		for (slot = 1; slot <= F3RP70_BUS_SLOTS; slot++) {
			unsigned int base = f3rp70_bus_module_index(unit, slot) *
					    F3RP70_BUS_IRQ_ENTRY_SIZE;

			ops->write8(ctx, F3RP70_BUS_REG_IRQ_TABLE,
				    base + F3RP70_BUS_IRQ_ENTRY_UNIT, (u8)unit);
			ops->write8(ctx, F3RP70_BUS_REG_IRQ_TABLE,
				    base + F3RP70_BUS_IRQ_ENTRY_SLOT, (u8)slot);
			ops->write32(ctx, F3RP70_BUS_REG_IRQ_TABLE,
				     base + F3RP70_BUS_IRQ_ENTRY_QID,
				     F3RP70_BUS_IRQ_QID_UNSET);
		}
	}

	ops->write8(ctx, F3RP70_BUS_REG_IRQ_TABLE,
		    F3RP70_BUS_IRQ_HEADER_OFFSET + F3RP70_BUS_IRQ_HDR_SELF_SLOT,
		    (u8)self_slot);
	ops->write16(ctx, F3RP70_BUS_REG_IRQ_TABLE,
		     F3RP70_BUS_IRQ_HEADER_OFFSET + F3RP70_BUS_IRQ_HDR_SOURCE_MASK,
		     f3rp70_bus_irq_source_mask(self_slot));
	return 0;
}

int f3rp70_bus_irq_table_write_io(const struct f3rp70_bus_mmio_ops *ops,
				  unsigned int unit, unsigned int slot,
				  const struct f3rp70_bus_io_irq_state *state)
{
	unsigned int base, i;
	void *ctx;

	if (!ops || !state || unit >= F3RP70_BUS_UNITS ||
	    !slot || slot > F3RP70_BUS_SLOTS ||
	    state->words > F3RP70_BUS_IRQ_MASK_WORDS)
		return -EINVAL;

	ctx = ops->context;
	base = f3rp70_bus_module_index(unit, slot) * F3RP70_BUS_IRQ_ENTRY_SIZE;
	ops->write8(ctx, F3RP70_BUS_REG_IRQ_TABLE,
		    base + F3RP70_BUS_IRQ_ENTRY_UNIT, (u8)unit);
	ops->write8(ctx, F3RP70_BUS_REG_IRQ_TABLE,
		    base + F3RP70_BUS_IRQ_ENTRY_SLOT, (u8)slot);
	for (i = 0; i < F3RP70_BUS_IRQ_MASK_WORDS; i++)
		ops->write16(ctx, F3RP70_BUS_REG_IRQ_TABLE,
			     base + F3RP70_BUS_IRQ_ENTRY_MASK + i * F3RP70_BUS_WORD_BYTES,
			     i < state->words ? state->mask[i] : 0);
	ops->write32(ctx, F3RP70_BUS_REG_IRQ_TABLE,
		     base + F3RP70_BUS_IRQ_ENTRY_SNDCNT, state->sndcnt);
	ops->write32(ctx, F3RP70_BUS_REG_IRQ_TABLE,
		     base + F3RP70_BUS_IRQ_ENTRY_QID, (u32)state->qid);

	ops->write16(ctx, F3RP70_BUS_REG_IRQ_TABLE,
		     F3RP70_BUS_IRQ_HEADER_OFFSET + F3RP70_BUS_IRQ_HDR_ERRCNT_IO,
		     state->errcnt_io);
	ops->write16(ctx, F3RP70_BUS_REG_IRQ_TABLE,
		     F3RP70_BUS_IRQ_HEADER_OFFSET + F3RP70_BUS_IRQ_HDR_ERRCNT_PASS,
		     state->errcnt_pass);
	ops->write16(ctx, F3RP70_BUS_REG_IRQ_TABLE,
		     F3RP70_BUS_IRQ_HEADER_OFFSET + F3RP70_BUS_IRQ_HDR_ERRCNT_BUS,
		     state->errcnt_bus);
	ops->write32(ctx, F3RP70_BUS_REG_IRQ_TABLE,
		     F3RP70_BUS_IRQ_HEADER_OFFSET + F3RP70_BUS_IRQ_HDR_ERRCODE_IO,
		     state->errcode_io);
	ops->write32(ctx, F3RP70_BUS_REG_IRQ_TABLE,
		     F3RP70_BUS_IRQ_HEADER_OFFSET + F3RP70_BUS_IRQ_HDR_ERRCODE_BUS,
		     state->errcode_bus);
	return 0;
}

int f3rp70_bus_irq_table_write_cpu(const struct f3rp70_bus_mmio_ops *ops,
				   unsigned int slot, int qid)
{
	unsigned int base;
	void *ctx;

	if (!ops || slot < 1 || slot > F3RP70_BUS_CPU_SLOTS)
		return -EINVAL;

	ctx = ops->context;
	base = f3rp70_bus_module_index(0, slot) * F3RP70_BUS_IRQ_ENTRY_SIZE;
	ops->write8(ctx, F3RP70_BUS_REG_IRQ_TABLE,
		    base + F3RP70_BUS_IRQ_ENTRY_UNIT, 0);
	ops->write8(ctx, F3RP70_BUS_REG_IRQ_TABLE,
		    base + F3RP70_BUS_IRQ_ENTRY_SLOT, (u8)slot);
	ops->write32(ctx, F3RP70_BUS_REG_IRQ_TABLE,
		     base + F3RP70_BUS_IRQ_ENTRY_QID, (u32)qid);
	return 0;
}

void f3rp70_bus_irq_table_clear(const struct f3rp70_bus_mmio_ops *ops)
{
	unsigned int i;

	if (!ops)
		return;
	for (i = 0; i < F3RP70_BUS_IRQ_TABLE_USED_BYTES; i += sizeof(u32))
		ops->write32(ops->context, F3RP70_BUS_REG_IRQ_TABLE, i, 0);
}
