// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2014-2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

#ifdef __KERNEL__
#include <linux/errno.h>
#include <linux/string.h>
#else
#include <errno.h>
#include <string.h>
#endif

#include "f3rp70_m3dev_link.h"

int f3rp70_m3dev_link_set_config(const struct m3dev_link_config *cfg,
				 struct f3rp70_m3dev_link_layout *out)
{
	struct f3rp70_m3dev_link_layout next;
	u32 total_rel = 0;
	u32 total_reg = 0;
	u32 off_rel = 0;
	u32 off_reg = 0;
	unsigned int i;

	if (!cfg || !out)
		return -EINVAL;

	for (i = 0; i < F3RP70_M3DEV_LINK_SYSTEMS; i++) {
		u16 rel = cfg->relay_count[i];
		u16 reg = cfg->register_count[i];

		if (rel > F3RP70_M3DEV_LINK_MAX_RELAYS ||
		    reg > F3RP70_M3DEV_LINK_MAX_REGS)
			return -F3RP70_M3DEV_ERR_INVALID_NUMBER;
		if ((rel & (F3RP70_M3DEV_LINK_RELAY_UNIT - 1U)) ||
		    (reg & (F3RP70_M3DEV_LINK_REG_UNIT - 1U)))
			return -F3RP70_M3DEV_ERR_INVALID_NUMBER;
		total_rel += rel;
		total_reg += reg;
	}
	if (total_rel > F3RP70_M3DEV_LINK_TOTAL_RELAYS ||
	    total_reg > F3RP70_M3DEV_LINK_TOTAL_REGS)
		return -F3RP70_M3DEV_ERR_INVALID_NUMBER;

	memset(&next, 0, sizeof(next));
	for (i = 0; i < F3RP70_M3DEV_LINK_SYSTEMS; i++) {
		next.rel[i].num = cfg->relay_count[i];
		next.rel[i].byte_offset = (u16)off_rel;
		next.reg[i].num = cfg->register_count[i];
		next.reg[i].byte_offset = (u16)off_reg;
		off_rel += cfg->relay_count[i] >> F3RP70_M3DEV_BYTE_SHIFT;
		off_reg += (u32)cfg->register_count[i] * sizeof(u16);
	}
	*out = next;
	return 0;
}

void f3rp70_m3dev_link_get_config(const struct f3rp70_m3dev_link_layout *layout,
				  struct m3dev_link_config *out)
{
	unsigned int i;

	if (!layout || !out)
		return;
	for (i = 0; i < F3RP70_M3DEV_LINK_SYSTEMS; i++) {
		out->relay_count[i] = layout->rel[i].num;
		out->register_count[i] = layout->reg[i].num;
	}
}

/*
 * Decode 1-based FA-M3 link address into 0-based system (0..7) and 0-based
 * device index inside that system, matching 4.14 devno = no / 10000 and
 * regno = (no - 1) % 10000. Multiples of 10000 yield regno == 9999 and are
 * rejected by the per-system limit.
 */
static int f3rp70_m3dev_link_decode(s32 no, u32 max_per_sys,
				    unsigned int *sys, u32 *idx)
{
	u32 devno;
	u32 regno;

	if (no <= 0)
		return -F3RP70_M3DEV_ERR_INVALID_NUMBER;
	devno = (u32)no / F3RP70_M3DEV_LINK_SYS_STRIDE;
	regno = (u32)(no - 1) % F3RP70_M3DEV_LINK_SYS_STRIDE;
	if (devno >= F3RP70_M3DEV_LINK_SYSTEMS || regno >= max_per_sys)
		return -F3RP70_M3DEV_ERR_INVALID_NUMBER;
	*sys = devno;
	*idx = regno;
	return 0;
}

static int f3rp70_m3dev_link_check_relay(const struct f3rp70_m3dev_link_layout *layout,
					 const u8 *relay_buf, s32 no,
					 u32 bit_count, u32 *base_byte,
					 u32 *start_bit)
{
	const struct f3rp70_m3dev_link_entry *ent;
	unsigned int sys = 0;
	u32 regno = 0;
	int ret;

	if (!layout || !base_byte || !start_bit)
		return -EINVAL;
	ret = f3rp70_m3dev_link_decode(no, F3RP70_M3DEV_LINK_MAX_RELAYS,
				       &sys, &regno);
	if (ret)
		return ret;
	ent = &layout->rel[sys];
	if (!bit_count || bit_count > ent->num || regno > ent->num - bit_count)
		return -F3RP70_M3DEV_ERR_INVALID_NUMBER;
	if (!relay_buf)
		return -F3RP70_M3DEV_ERR_NO_DEVICE;
	*base_byte = ent->byte_offset;
	*start_bit = regno;
	return 0;
}

int f3rp70_m3dev_link_read_relay(const struct f3rp70_m3dev_link_layout *layout,
				 const u8 *relay_buf, s32 no, s32 num,
				 u16 *out)
{
	u32 base = 0;
	u32 start_bit = 0;
	u32 bit_count;
	u32 i;
	int ret;

	if (!out)
		return -EINVAL;
	if (num <= 0 || (u32)num > F3RP70_M3DEV_LINK_MAX_RELAY_WORDS)
		return -F3RP70_M3DEV_ERR_INVALID_NUMBER;
	bit_count = (u32)num << F3RP70_M3DEV_WORD_SHIFT;
	ret = f3rp70_m3dev_link_check_relay(layout, relay_buf, no, bit_count,
					    &base, &start_bit);
	if (ret)
		return ret;

	memset(out, 0, (size_t)num * sizeof(*out));
	for (i = 0; i < bit_count; i++) {
		u32 pos = start_bit + i;
		u8 bit = (relay_buf[base + (pos >> F3RP70_M3DEV_BYTE_SHIFT)] >>
			  (pos & F3RP70_M3DEV_BYTE_MASK)) & 1U;

		if (bit)
			out[i >> F3RP70_M3DEV_WORD_SHIFT] |=
				(u16)(1U << (i & F3RP70_M3DEV_WORD_BIT_MASK));
	}
	return 0;
}

int f3rp70_m3dev_link_write_relay(const struct f3rp70_m3dev_link_layout *layout,
				  u8 *relay_buf, s32 no, s32 num,
				  const u16 *in)
{
	u32 base = 0;
	u32 start_bit = 0;
	u32 bit_count;
	u32 i;
	int ret;

	if (!in)
		return -EINVAL;
	if (num <= 0 || (u32)num > F3RP70_M3DEV_LINK_MAX_RELAY_WORDS)
		return -F3RP70_M3DEV_ERR_INVALID_NUMBER;
	bit_count = (u32)num << F3RP70_M3DEV_WORD_SHIFT;
	ret = f3rp70_m3dev_link_check_relay(layout, relay_buf, no, bit_count,
					    &base, &start_bit);
	if (ret)
		return ret;

	for (i = 0; i < bit_count; i++) {
		u32 pos = start_bit + i;
		u8 *dst = &relay_buf[base + (pos >> F3RP70_M3DEV_BYTE_SHIFT)];
		u8 mask = (u8)(1U << (pos & F3RP70_M3DEV_BYTE_MASK));
		u8 bit = (in[i >> F3RP70_M3DEV_WORD_SHIFT] >>
			  (i & F3RP70_M3DEV_WORD_BIT_MASK)) & 1U;

		if (bit)
			*dst |= mask;
		else
			*dst &= (u8)~mask;
	}
	return 0;
}

int f3rp70_m3dev_link_read_relay_b(const struct f3rp70_m3dev_link_layout *layout,
				   const u8 *relay_buf, s32 no, s32 num,
				   u8 *out)
{
	u32 base = 0;
	u32 start_bit = 0;
	u32 i;
	int ret;

	if (!out)
		return -EINVAL;
	if (num <= 0 || (u32)num > F3RP70_M3DEV_LINK_MAX_RELAYS)
		return -F3RP70_M3DEV_ERR_INVALID_NUMBER;
	ret = f3rp70_m3dev_link_check_relay(layout, relay_buf, no, (u32)num,
					    &base, &start_bit);
	if (ret)
		return ret;

	for (i = 0; i < (u32)num; i++) {
		u32 pos = start_bit + i;

		out[i] = (relay_buf[base + (pos >> F3RP70_M3DEV_BYTE_SHIFT)] >>
			  (pos & F3RP70_M3DEV_BYTE_MASK)) & 1U;
	}
	return 0;
}

int f3rp70_m3dev_link_write_relay_b(const struct f3rp70_m3dev_link_layout *layout,
				    u8 *relay_buf, s32 no, s32 num,
				    const u8 *in)
{
	u32 base = 0;
	u32 start_bit = 0;
	u32 i;
	int ret;

	if (!in)
		return -EINVAL;
	if (num <= 0 || (u32)num > F3RP70_M3DEV_LINK_MAX_RELAYS)
		return -F3RP70_M3DEV_ERR_INVALID_NUMBER;
	ret = f3rp70_m3dev_link_check_relay(layout, relay_buf, no, (u32)num,
					    &base, &start_bit);
	if (ret)
		return ret;

	for (i = 0; i < (u32)num; i++) {
		u32 pos = start_bit + i;
		u8 *dst = &relay_buf[base + (pos >> F3RP70_M3DEV_BYTE_SHIFT)];
		u8 mask = (u8)(1U << (pos & F3RP70_M3DEV_BYTE_MASK));

		if (in[i])
			*dst |= mask;
		else
			*dst &= (u8)~mask;
	}
	return 0;
}

static int f3rp70_m3dev_link_check_reg(const struct f3rp70_m3dev_link_layout *layout,
				       const u8 *reg_buf, s32 no, s32 num,
				       size_t *byte_offset)
{
	const struct f3rp70_m3dev_link_entry *ent;
	unsigned int sys = 0;
	u32 regno = 0;
	int ret;

	if (!layout || !byte_offset)
		return -EINVAL;
	ret = f3rp70_m3dev_link_decode(no, F3RP70_M3DEV_LINK_MAX_REGS,
				       &sys, &regno);
	if (ret)
		return ret;
	ent = &layout->reg[sys];
	if (num <= 0 || (u32)num > ent->num || regno > ent->num - (u32)num)
		return -F3RP70_M3DEV_ERR_INVALID_NUMBER;
	if (!reg_buf)
		return -F3RP70_M3DEV_ERR_NO_DEVICE;
	*byte_offset = (size_t)ent->byte_offset + (size_t)regno * sizeof(u16);
	return 0;
}

int f3rp70_m3dev_link_read_reg(const struct f3rp70_m3dev_link_layout *layout,
			       const u8 *reg_buf, s32 no, s32 num, u16 *out)
{
	size_t off = 0;
	u32 i;
	int ret;

	if (!out)
		return -EINVAL;
	ret = f3rp70_m3dev_link_check_reg(layout, reg_buf, no, num, &off);
	if (ret)
		return ret;

	for (i = 0; i < (u32)num; i++) {
		size_t pos = off + (size_t)i * sizeof(u16);

		out[i] = (u16)reg_buf[pos] | ((u16)reg_buf[pos + 1] << 8);
	}
	return 0;
}

int f3rp70_m3dev_link_write_reg(const struct f3rp70_m3dev_link_layout *layout,
				u8 *reg_buf, s32 no, s32 num, const u16 *in)
{
	size_t off = 0;
	u32 i;
	int ret;

	if (!in)
		return -EINVAL;
	ret = f3rp70_m3dev_link_check_reg(layout, reg_buf, no, num, &off);
	if (ret)
		return ret;

	for (i = 0; i < (u32)num; i++) {
		size_t pos = off + (size_t)i * sizeof(u16);

		reg_buf[pos] = (u8)(in[i] & 0xffU);
		reg_buf[pos + 1] = (u8)(in[i] >> 8);
	}
	return 0;
}
