/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (C) 2014-2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

#ifndef F3RP70_M3DEV_LINK_H
#define F3RP70_M3DEV_LINK_H

#include "f3rp70_m3dev_table.h"
#include "f3rp70_m3dev_uapi.h"

#define F3RP70_M3DEV_LINK_SYS_STRIDE	10000U
#define F3RP70_M3DEV_LINK_MAX_RELAYS	8192U
#define F3RP70_M3DEV_LINK_MAX_REGS	8192U
/*
 * 4.14 specification allows up to 8 link systems, while total allocated
 * link memory across all 8 systems is capped at 2 full modules (16,384
 * relays and 16,384 registers).
 */
#define F3RP70_M3DEV_LINK_TOTAL_RELAYS	(F3RP70_M3DEV_LINK_MAX_RELAYS * 2U)
#define F3RP70_M3DEV_LINK_TOTAL_REGS	(F3RP70_M3DEV_LINK_MAX_REGS * 2U)
#define F3RP70_M3DEV_LINK_RELAY_BYTES \
	(F3RP70_M3DEV_LINK_TOTAL_RELAYS / F3RP70_M3DEV_BYTE_BITS)
#define F3RP70_M3DEV_LINK_REG_BYTES	(F3RP70_M3DEV_LINK_TOTAL_REGS * 2U)
#define F3RP70_M3DEV_LINK_RELAY_UNIT	16U
#define F3RP70_M3DEV_LINK_REG_UNIT	2U
#define F3RP70_M3DEV_LINK_MAX_RELAY_WORDS \
	(F3RP70_M3DEV_LINK_MAX_RELAYS / F3RP70_M3DEV_LINK_RELAY_UNIT)

struct f3rp70_m3dev_link_entry {
	u16 num;
	u16 byte_offset;
};

struct f3rp70_m3dev_link_layout {
	struct f3rp70_m3dev_link_entry rel[F3RP70_M3DEV_LINK_SYSTEMS];
	struct f3rp70_m3dev_link_entry reg[F3RP70_M3DEV_LINK_SYSTEMS];
};

int f3rp70_m3dev_link_set_config(const struct m3dev_link_config *cfg,
				 struct f3rp70_m3dev_link_layout *out);
void f3rp70_m3dev_link_get_config(const struct f3rp70_m3dev_link_layout *layout,
				  struct m3dev_link_config *out);

int f3rp70_m3dev_link_read_relay(const struct f3rp70_m3dev_link_layout *layout,
				 const u8 *relay_buf, s32 no, s32 num,
				 u16 *out);
int f3rp70_m3dev_link_write_relay(const struct f3rp70_m3dev_link_layout *layout,
				  u8 *relay_buf, s32 no, s32 num,
				  const u16 *in);
int f3rp70_m3dev_link_read_relay_b(const struct f3rp70_m3dev_link_layout *layout,
				   const u8 *relay_buf, s32 no, s32 num,
				   u8 *out);
int f3rp70_m3dev_link_write_relay_b(const struct f3rp70_m3dev_link_layout *layout,
				    u8 *relay_buf, s32 no, s32 num,
				    const u8 *in);
int f3rp70_m3dev_link_read_reg(const struct f3rp70_m3dev_link_layout *layout,
			       const u8 *reg_buf, s32 no, s32 num, u16 *out);
int f3rp70_m3dev_link_write_reg(const struct f3rp70_m3dev_link_layout *layout,
				u8 *reg_buf, s32 no, s32 num, const u16 *in);

#endif
