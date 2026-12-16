/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (C) 2014-2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

#ifndef F3RP70_M3DEV_SHARED_H
#define F3RP70_M3DEV_SHARED_H

#include "f3rp70_m3dev_table.h"
#include "f3rp70_m3dev_uapi.h"

#define F3RP70_M3DEV_SHARED_SLOTS	4U
#define F3RP70_M3DEV_COM_MAX_RELAYS	2048U
#define F3RP70_M3DEV_COM_MAX_RELAY_WORDS \
	(F3RP70_M3DEV_COM_MAX_RELAYS / F3RP70_M3DEV_WORD_BITS)
#define F3RP70_M3DEV_EXCOM_MAX_RELAYS	2048U
#define F3RP70_M3DEV_COM_MAX_REGS	1024U
#define F3RP70_M3DEV_EXCOM_MAX_REGS	3072U
#define F3RP70_M3DEV_COM_RELAY_UNIT	32U
#define F3RP70_M3DEV_COM_REG_UNIT	2U
/*
 * Extended COM area (4.14 F3CRA.ext_e) starts immediately after normal COM:
 * 2048 relays (128 words = 0x100 B) + 1024 registers (0x800 B) = 0x900 B (1152 W).
 */
#define F3RP70_M3DEV_EXCOM_BASE_WORD	(0x900U / sizeof(u16))

struct f3rp70_m3dev_shared_entry {
	u16 pos;
	u16 num;
	u16 word_offset;
};

struct f3rp70_m3dev_shared_layout {
	struct f3rp70_m3dev_shared_entry rel[F3RP70_M3DEV_SHARED_SLOTS * 2U];
	struct f3rp70_m3dev_shared_entry reg[F3RP70_M3DEV_SHARED_SLOTS * 2U];
};

struct f3rp70_m3dev_shared_io {
	void *context;
	int (*read16)(void *context, unsigned int slot,
		      unsigned int word_offset, u16 *buf, unsigned int words);
	int (*write16)(void *context, unsigned int slot,
		       unsigned int word_offset, const u16 *buf,
		       unsigned int words);
};

int f3rp70_m3dev_shared_set_config(const struct m3dev_com_config *cfg,
				   struct f3rp70_m3dev_shared_layout *out);
void f3rp70_m3dev_shared_get_config(const struct f3rp70_m3dev_shared_layout *layout,
				    struct m3dev_com_config *out);

int f3rp70_m3dev_shared_read_relay(const struct f3rp70_m3dev_shared_layout *layout,
				   const struct f3rp70_m3dev_shared_io *io,
				   s32 no, s32 num, u16 *out);
int f3rp70_m3dev_shared_write_relay(const struct f3rp70_m3dev_shared_layout *layout,
				    const struct f3rp70_m3dev_shared_io *io,
				    s32 no, s32 num, const u16 *in);
int f3rp70_m3dev_shared_read_relay_b(const struct f3rp70_m3dev_shared_layout *layout,
				     const struct f3rp70_m3dev_shared_io *io,
				     s32 no, s32 num, u8 *out);
int f3rp70_m3dev_shared_write_relay_b(const struct f3rp70_m3dev_shared_layout *layout,
				      const struct f3rp70_m3dev_shared_io *io,
				      s32 no, s32 num, const u8 *in);
int f3rp70_m3dev_shared_read_reg(const struct f3rp70_m3dev_shared_layout *layout,
				 const struct f3rp70_m3dev_shared_io *io,
				 s32 no, s32 num, u16 *out);
int f3rp70_m3dev_shared_write_reg(const struct f3rp70_m3dev_shared_layout *layout,
				  const struct f3rp70_m3dev_shared_io *io,
				  s32 no, s32 num, const u16 *in);

#endif
