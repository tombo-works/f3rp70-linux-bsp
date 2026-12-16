/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 Tombo Works */

#ifndef F3RP70_M3DEV_TABLE_H
#define F3RP70_M3DEV_TABLE_H

#ifdef __KERNEL__
#include <linux/types.h>
#else
#include <stdbool.h>
#include <stddef.h>

#ifndef F3RP70_HOST_TYPES_DEFINED
#define F3RP70_HOST_TYPES_DEFINED
#include <stdint.h>
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int32_t s32;
typedef int64_t s64;
#endif
#endif

/* Shared bit/word packing constants for internal, shared, and link tables. */
#define F3RP70_M3DEV_BYTE_BITS		8U
#define F3RP70_M3DEV_BYTE_SHIFT		3U
#define F3RP70_M3DEV_BYTE_MASK		(F3RP70_M3DEV_BYTE_BITS - 1U)
#define F3RP70_M3DEV_WORD_BITS		16U
#define F3RP70_M3DEV_WORD_SHIFT		4U
#define F3RP70_M3DEV_WORD_BIT_MASK	(F3RP70_M3DEV_WORD_BITS - 1U)
#define F3RP70_M3DEV_WORD_MASK		0xffffU

#define F3RP70_M3DEV_DEFAULT_RELAYS	32768U
#define F3RP70_M3DEV_DEFAULT_REGISTERS	32768U
#define F3RP70_M3DEV_RELAY_UNIT		32U
#define F3RP70_M3DEV_REGISTER_UNIT	2U
#define F3RP70_M3DEV_MAX_RAM_BYTES	(16U * 1024U * 1024U)
#define F3RP70_M3DEV_SRAM_LIMIT		0x780000U

struct f3rp70_m3dev_table_io {
	void *context;
	int (*read_relay)(void *context, size_t offset, u8 *buf, size_t len);
	int (*write_relay)(void *context, size_t offset, const u8 *buf,
			   size_t len);
	int (*read_reg)(void *context, size_t offset, u8 *buf, size_t len);
	int (*write_reg)(void *context, size_t offset, const u8 *buf,
			 size_t len);
};

struct f3rp70_m3dev_table_layout {
	u32 location;
	u32 relay_bits;
	u32 register_words;
	size_t relay_bytes;
	size_t register_bytes;
};

int f3rp70_m3dev_table_validate_config(u32 location, u32 relay_bits,
				       u32 register_words,
				       struct f3rp70_m3dev_table_layout *out);
int f3rp70_m3dev_table_read_relay(const struct f3rp70_m3dev_table_layout *layout,
				  const struct f3rp70_m3dev_table_io *io,
				  s32 no, s32 num, u16 *out);
int f3rp70_m3dev_table_write_relay(const struct f3rp70_m3dev_table_layout *layout,
				   const struct f3rp70_m3dev_table_io *io,
				   s32 no, s32 num, const u16 *in);
int f3rp70_m3dev_table_read_relay_b(const struct f3rp70_m3dev_table_layout *layout,
				    const struct f3rp70_m3dev_table_io *io,
				    s32 no, s32 num, u8 *out);
int f3rp70_m3dev_table_write_relay_b(const struct f3rp70_m3dev_table_layout *layout,
				     const struct f3rp70_m3dev_table_io *io,
				     s32 no, s32 num, const u8 *in);
int f3rp70_m3dev_table_read_reg(const struct f3rp70_m3dev_table_layout *layout,
				const struct f3rp70_m3dev_table_io *io,
				s32 no, s32 num, u16 *out);
int f3rp70_m3dev_table_write_reg(const struct f3rp70_m3dev_table_layout *layout,
				 const struct f3rp70_m3dev_table_io *io,
				 s32 no, s32 num, const u16 *in);

#endif
