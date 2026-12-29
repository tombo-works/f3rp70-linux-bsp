/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 Tombo Works */

#ifndef F3RP70_BUS_ACCESS_H
#define F3RP70_BUS_ACCESS_H

#include "f3rp70_bus.h"
#include "f3rp70_bus_regs.h"

/* Low-level MMIO callbacks, injected by the kernel driver or host tests. */
struct f3rp70_bus_mmio_ops {
	void *context;
	u8 (*read8)(void *context, enum f3rp70_bus_region region,
		    unsigned int offset);
	u16 (*read16)(void *context, enum f3rp70_bus_region region,
		      unsigned int offset);
	u32 (*read32)(void *context, enum f3rp70_bus_region region,
		      unsigned int offset);
	void (*write8)(void *context, enum f3rp70_bus_region region,
		       unsigned int offset, u8 value);
	void (*write16)(void *context, enum f3rp70_bus_region region,
			unsigned int offset, u16 value);
	void (*write32)(void *context, enum f3rp70_bus_region region,
			unsigned int offset, u32 value);
};

/* Shared BIC high-window helpers used by both access and cpu_com modules. */
static inline bool f3rp70_bus_access_bic_high_valid(unsigned int offset,
						    unsigned int size)
{
	return offset >= F3RP70_BUS_BIC_HIGH_OFFSET &&
	       offset <= F3RP70_BUS_BIC_SIZE - size;
}

static inline u8 f3rp70_bus_access_bic_read8(const struct f3rp70_bus_mmio_ops *ops,
					     unsigned int offset)
{
	if (!f3rp70_bus_access_bic_high_valid(offset, sizeof(u8)))
		return 0;
	return ops->read8(ops->context, F3RP70_BUS_REG_BIC_HIGH,
			  offset - F3RP70_BUS_BIC_HIGH_OFFSET);
}

static inline u16 f3rp70_bus_access_bic_read16(const struct f3rp70_bus_mmio_ops *ops,
					       unsigned int offset)
{
	if (!f3rp70_bus_access_bic_high_valid(offset, sizeof(u16)))
		return 0;
	return ops->read16(ops->context, F3RP70_BUS_REG_BIC_HIGH,
			   offset - F3RP70_BUS_BIC_HIGH_OFFSET);
}

static inline u32 f3rp70_bus_access_bic_read32(const struct f3rp70_bus_mmio_ops *ops,
					       unsigned int offset)
{
	if (!f3rp70_bus_access_bic_high_valid(offset, sizeof(u32)))
		return 0;
	return ops->read32(ops->context, F3RP70_BUS_REG_BIC_HIGH,
			   offset - F3RP70_BUS_BIC_HIGH_OFFSET);
}

static inline void f3rp70_bus_access_bic_write8(const struct f3rp70_bus_mmio_ops *ops,
						unsigned int offset, u8 value)
{
	if (!f3rp70_bus_access_bic_high_valid(offset, sizeof(u8)))
		return;
	ops->write8(ops->context, F3RP70_BUS_REG_BIC_HIGH,
		    offset - F3RP70_BUS_BIC_HIGH_OFFSET, value);
}

static inline void f3rp70_bus_access_bic_write16(const struct f3rp70_bus_mmio_ops *ops,
						 unsigned int offset, u16 value)
{
	if (!f3rp70_bus_access_bic_high_valid(offset, sizeof(u16)))
		return;
	ops->write16(ops->context, F3RP70_BUS_REG_BIC_HIGH,
		     offset - F3RP70_BUS_BIC_HIGH_OFFSET, value);
}

static inline void f3rp70_bus_access_bic_write32(const struct f3rp70_bus_mmio_ops *ops,
						 unsigned int offset, u32 value)
{
	if (!f3rp70_bus_access_bic_high_valid(offset, sizeof(u32)))
		return;
	ops->write32(ops->context, F3RP70_BUS_REG_BIC_HIGH,
		     offset - F3RP70_BUS_BIC_HIGH_OFFSET, value);
}

/*
 * BIC 32-bit address and count registers expect swapped 16-bit halves because
 * the legacy 16-bit big-endian FA-M3 bus places MSW at the lower 16-bit word
 * (legacy WORDSWAP macro).
 */
static inline u32 f3rp70_bus_access_wordswap(u32 value)
{
	return (value >> 16) | (value << 16);
}

/*
 * Logical bus address: unit [24:22], slot-1 [21:18], module offset [17:0].
 * BIC expects swapped 16-bit halves (legacy WORDSWAP).
 */
static inline u32 f3rp70_bus_access_encode_addr(unsigned int unit,
						unsigned int slot,
						u32 byte_addr)
{
	u32 logical = (unit << F3RP70_BUS_ADDR_UNIT_SHIFT) |
		      ((slot - 1U) << F3RP70_BUS_ADDR_SLOT_SHIFT) |
		      (byte_addr & F3RP70_BUS_ADDRESS_MASK);

	return f3rp70_bus_access_wordswap(logical);
}

int f3rp70_bus_access_bic_wait(const struct f3rp70_bus_mmio_ops *ops,
			       unsigned int bank);
int f3rp70_bus_access_bank_error(const struct f3rp70_bus_mmio_ops *ops,
				 unsigned int bank);

int f3rp70_bus_access_read_system(const struct f3rp70_bus_mmio_ops *ops,
				  struct f3rp70_bus_system *system);
int f3rp70_bus_access_read_module_raw(const struct f3rp70_bus_mmio_ops *ops,
				      unsigned int unit, unsigned int slot,
				      struct f3rp70_bus_module_info *info);
int f3rp70_bus_access_read_module(const struct f3rp70_bus_mmio_ops *ops,
				  unsigned int unit, unsigned int slot,
				  struct f3rp70_bus_module_info *info);
int f3rp70_bus_access_mark_prepared(const struct f3rp70_bus_mmio_ops *ops,
				    unsigned int unit, unsigned int slot);

int f3rp70_bus_access_io_read(const struct f3rp70_bus_mmio_ops *ops,
			      const struct f3rp70_bus_io_addr *addr,
			      void *data, unsigned int words);
int f3rp70_bus_access_io_write(const struct f3rp70_bus_mmio_ops *ops,
			       const struct f3rp70_bus_io_addr *addr,
			       const void *data, unsigned int words);
int f3rp70_bus_access_io_update_masked32(const struct f3rp70_bus_mmio_ops *ops,
					 const struct f3rp70_bus_io_addr *addr,
					 const u32 *data_mask_pairs,
					 unsigned int words);

int f3rp70_bus_access_ras_read_control(const struct f3rp70_bus_mmio_ops *ops,
				       enum f3rp70_bus_ras_source source,
				       u8 *value);
int f3rp70_bus_access_ras_write_control(const struct f3rp70_bus_mmio_ops *ops,
					enum f3rp70_bus_ras_source source,
					u8 value);
int f3rp70_bus_access_ras_read_status(const struct f3rp70_bus_mmio_ops *ops,
				      enum f3rp70_bus_ras_source source,
				      u8 *value);
int f3rp70_bus_access_ras_write_status(const struct f3rp70_bus_mmio_ops *ops,
				       enum f3rp70_bus_ras_source source,
				       u8 value);
int f3rp70_bus_access_ras_read_alarm_control(const struct f3rp70_bus_mmio_ops *ops,
					     u32 *value);
int f3rp70_bus_access_ras_write_alarm_control(const struct f3rp70_bus_mmio_ops *ops,
					      u32 value);
int f3rp70_bus_access_ras_read_alarm_status(const struct f3rp70_bus_mmio_ops *ops,
					    u32 *value);
int f3rp70_bus_access_ras_reset(const struct f3rp70_bus_mmio_ops *ops);
int f3rp70_bus_access_ras_read_cpu_status(const struct f3rp70_bus_mmio_ops *ops,
					  unsigned int target_slot, u8 *status);
int f3rp70_bus_access_ras_send_cpu_fail(const struct f3rp70_bus_mmio_ops *ops,
					unsigned int target_slot);
int f3rp70_bus_access_ras_assert_system_fail(const struct f3rp70_bus_mmio_ops *ops);
int f3rp70_bus_access_ras_read_lr_status(const struct f3rp70_bus_mmio_ops *ops,
					 unsigned int slot, u32 *status);

void f3rp70_bus_access_wdt_start(const struct f3rp70_bus_mmio_ops *ops,
				 bool reset_on_timeout);
void f3rp70_bus_access_wdt_stop(const struct f3rp70_bus_mmio_ops *ops);
void f3rp70_bus_access_wdt_kick(const struct f3rp70_bus_mmio_ops *ops);

#endif
