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

#include "f3rp70_m3dev_shared.h"

#define F3RP70_M3DEV_SHARED_CHUNK_WORDS	64U

static inline unsigned int f3rp70_m3dev_shared_bits_to_words(unsigned int bits)
{
	return (bits + F3RP70_M3DEV_WORD_BITS - 1U) / F3RP70_M3DEV_WORD_BITS;
}

int f3rp70_m3dev_shared_set_config(const struct m3dev_com_config *cfg,
				   struct f3rp70_m3dev_shared_layout *out)
{
	u32 sum_rel = 0, sum_exrel = 0, sum_reg = 0, sum_exreg = 0;
	u16 pos, expos, word_off, exword_off;
	unsigned int i;

	if (!cfg || !out)
		return -EINVAL;

	for (i = 0; i < F3RP70_M3DEV_SHARED_SLOTS; i++) {
		if ((cfg->com.relay_count[i] &
		     (F3RP70_M3DEV_COM_RELAY_UNIT - 1U)) ||
		    (cfg->ext_com.relay_count[i] &
		     (F3RP70_M3DEV_COM_RELAY_UNIT - 1U)) ||
		    (cfg->com.register_count[i] &
		     (F3RP70_M3DEV_COM_REG_UNIT - 1U)) ||
		    (cfg->ext_com.register_count[i] &
		     (F3RP70_M3DEV_COM_REG_UNIT - 1U)))
			return -F3RP70_M3DEV_ERR_INVALID_NUMBER;

		sum_rel += cfg->com.relay_count[i];
		sum_exrel += cfg->ext_com.relay_count[i];
		sum_reg += cfg->com.register_count[i];
		sum_exreg += cfg->ext_com.register_count[i];
	}

	if (sum_rel > F3RP70_M3DEV_COM_MAX_RELAYS ||
	    sum_exrel > F3RP70_M3DEV_EXCOM_MAX_RELAYS ||
	    sum_reg > F3RP70_M3DEV_COM_MAX_REGS ||
	    sum_exreg > F3RP70_M3DEV_EXCOM_MAX_REGS)
		return -F3RP70_M3DEV_ERR_INVALID_NUMBER;

	/*
	 * Legacy CRA layout packs all 4 CPUs' relays first, then continues
	 * without resetting the word offset to pack all 4 CPUs' registers.
	 */
	pos = 1;
	expos = F3RP70_M3DEV_COM_MAX_RELAYS + 1U;
	word_off = 0;
	exword_off = F3RP70_M3DEV_EXCOM_BASE_WORD;
	for (i = 0; i < F3RP70_M3DEV_SHARED_SLOTS; i++) {
		out->rel[i].pos = pos;
		out->rel[i].num = cfg->com.relay_count[i];
		out->rel[i].word_offset = word_off;
		out->rel[i + F3RP70_M3DEV_SHARED_SLOTS].pos = expos;
		out->rel[i + F3RP70_M3DEV_SHARED_SLOTS].num =
			cfg->ext_com.relay_count[i];
		out->rel[i + F3RP70_M3DEV_SHARED_SLOTS].word_offset = exword_off;

		pos += cfg->com.relay_count[i];
		expos += cfg->ext_com.relay_count[i];
		word_off += cfg->com.relay_count[i] / F3RP70_M3DEV_WORD_BITS;
		exword_off += cfg->ext_com.relay_count[i] /
			      F3RP70_M3DEV_WORD_BITS;
	}

	pos = 1;
	expos = F3RP70_M3DEV_COM_MAX_REGS + 1U;
	for (i = 0; i < F3RP70_M3DEV_SHARED_SLOTS; i++) {
		out->reg[i].pos = pos;
		out->reg[i].num = cfg->com.register_count[i];
		out->reg[i].word_offset = word_off;
		out->reg[i + F3RP70_M3DEV_SHARED_SLOTS].pos = expos;
		out->reg[i + F3RP70_M3DEV_SHARED_SLOTS].num =
			cfg->ext_com.register_count[i];
		out->reg[i + F3RP70_M3DEV_SHARED_SLOTS].word_offset = exword_off;

		pos += cfg->com.register_count[i];
		expos += cfg->ext_com.register_count[i];
		word_off += cfg->com.register_count[i];
		exword_off += cfg->ext_com.register_count[i];
	}
	return 0;
}

void f3rp70_m3dev_shared_get_config(const struct f3rp70_m3dev_shared_layout *layout,
				    struct m3dev_com_config *out)
{
	unsigned int i;

	if (!layout || !out)
		return;
	for (i = 0; i < F3RP70_M3DEV_SHARED_SLOTS; i++) {
		out->com.relay_count[i] = layout->rel[i].num;
		out->com.register_count[i] = layout->reg[i].num;
		out->ext_com.relay_count[i] =
			layout->rel[i + F3RP70_M3DEV_SHARED_SLOTS].num;
		out->ext_com.register_count[i] =
			layout->reg[i + F3RP70_M3DEV_SHARED_SLOTS].num;
	}
}

static int f3rp70_m3dev_shared_select_table(const struct f3rp70_m3dev_shared_entry *entries,
					    u32 base_limit, u32 ext_limit,
					    s32 no, u32 span,
					    const struct f3rp70_m3dev_shared_entry **dtbl_out,
					    u32 *start_out, u32 *terminal_out)
{
	const struct f3rp70_m3dev_shared_entry *dtbl, *last;
	u32 start, terminal, last_1based;

	if (no < 1 || !span)
		return -F3RP70_M3DEV_ERR_INVALID_NUMBER;

	start = (u32)(no - 1);
	if (start < base_limit)
		dtbl = entries;
	else if (start < base_limit + ext_limit)
		dtbl = entries + F3RP70_M3DEV_SHARED_SLOTS;
	else
		return -F3RP70_M3DEV_ERR_INVALID_NUMBER;

	if (span > base_limit + ext_limit)
		return -F3RP70_M3DEV_ERR_INVALID_NUMBER;
	terminal = start + span - 1U;
	last = &dtbl[F3RP70_M3DEV_SHARED_SLOTS - 1U];
	if (!last->pos)
		return -F3RP70_M3DEV_ERR_INVALID_NUMBER;
	last_1based = (u32)last->pos + (u32)last->num - 1U;
	if (terminal + 1U > last_1based)
		return -F3RP70_M3DEV_ERR_INVALID_NUMBER;

	*dtbl_out = dtbl;
	*start_out = start;
	*terminal_out = terminal;
	return 0;
}

static int f3rp70_m3dev_shared_read_bits_slot(const struct f3rp70_m3dev_shared_io *io,
					      unsigned int slot,
					      unsigned int word_off,
					      unsigned int sft,
					      unsigned int bits, u16 *dst)
{
	u16 raw[F3RP70_M3DEV_SHARED_CHUNK_WORDS + 1U];
	unsigned int rem_bits = bits;

	while (rem_bits) {
		unsigned int out_words =
			f3rp70_m3dev_shared_bits_to_words(rem_bits);
		unsigned int chunk_bits = rem_bits;
		unsigned int raw_words, i;
		int ret;

		if (out_words > F3RP70_M3DEV_SHARED_CHUNK_WORDS) {
			out_words = F3RP70_M3DEV_SHARED_CHUNK_WORDS;
			chunk_bits = out_words * F3RP70_M3DEV_WORD_BITS;
		}
		raw_words = f3rp70_m3dev_shared_bits_to_words(chunk_bits + sft);

		ret = io->read16(io->context, slot, word_off, raw, raw_words);
		/*
		 * 4.14 f3rp7x_dev.c compatibility: an absent peer CPU slot
		 * (-ENXIO) reads back as all zeroes and silently ignores writes.
		 */
		if (ret == -ENXIO) {
			memset(dst, 0,
			       f3rp70_m3dev_shared_bits_to_words(rem_bits) *
			       sizeof(*dst));
			return 0;
		}
		if (ret == -ENODEV)
			return -ENODEV;
		if (ret)
			return -F3RP70_M3DEV_ERR_INTERNAL;

		for (i = 0; i < out_words; i++) {
			u16 val = (u16)(raw[i] >> sft);

			if (sft && i + 1U < raw_words)
				val |= (u16)(raw[i + 1U] <<
					     (F3RP70_M3DEV_WORD_BITS - sft));
			dst[i] = val;
		}
		word_off += out_words;
		dst += out_words;
		rem_bits -= chunk_bits;
	}
	return 0;
}

static int f3rp70_m3dev_shared_write_bits_slot(const struct f3rp70_m3dev_shared_io *io,
					       unsigned int slot,
					       unsigned int word_off,
					       unsigned int sft,
					       unsigned int bits,
					       const u16 *src)
{
	u16 raw[F3RP70_M3DEV_SHARED_CHUNK_WORDS + 1U];
	unsigned int rem_bits = bits;

	while (rem_bits) {
		unsigned int in_words =
			f3rp70_m3dev_shared_bits_to_words(rem_bits);
		unsigned int chunk_bits = rem_bits;
		unsigned int raw_words, end_bit, i;
		int ret;

		if (in_words > F3RP70_M3DEV_SHARED_CHUNK_WORDS) {
			in_words = F3RP70_M3DEV_SHARED_CHUNK_WORDS;
			chunk_bits = in_words * F3RP70_M3DEV_WORD_BITS;
		}
		raw_words = f3rp70_m3dev_shared_bits_to_words(chunk_bits + sft);
		end_bit = (chunk_bits + sft - 1U) & F3RP70_M3DEV_WORD_BIT_MASK;

		/*
		 * Skip the remote CRA read16 when overwriting aligned full
		 * 16-bit words; RMW is only needed if the leading or trailing
		 * word is partial.
		 */
		if (!sft && end_bit == F3RP70_M3DEV_WORD_BIT_MASK) {
			ret = io->write16(io->context, slot, word_off, src,
					  in_words);
			if (ret == -ENXIO)
				return 0;
			if (ret == -ENODEV)
				return -ENODEV;
			if (ret)
				return -F3RP70_M3DEV_ERR_INTERNAL;
			word_off += in_words;
			src += in_words;
			rem_bits -= chunk_bits;
			continue;
		}

		ret = io->read16(io->context, slot, word_off, raw, raw_words);
		if (ret == -ENXIO)
			return 0;
		if (ret == -ENODEV)
			return -ENODEV;
		if (ret)
			return -F3RP70_M3DEV_ERR_INTERNAL;

		for (i = 0; i < raw_words; i++) {
			u16 wval = 0;
			u16 dmask = 0;

			if (i < in_words)
				wval |= (u16)(src[i] << sft);
			if (sft && i > 0 && i - 1U < in_words)
				wval |= (u16)(src[i - 1U] >>
					      (F3RP70_M3DEV_WORD_BITS - sft));
			if (i == 0 && sft)
				dmask |= (u16)(F3RP70_M3DEV_WORD_MASK >>
					       (F3RP70_M3DEV_WORD_BITS - sft));
			if (i == raw_words - 1U &&
			    end_bit < F3RP70_M3DEV_WORD_BIT_MASK)
				dmask |= (u16)(F3RP70_M3DEV_WORD_MASK <<
					       (end_bit + 1U));
			raw[i] = (u16)((raw[i] & dmask) | (wval & ~dmask));
		}

		ret = io->write16(io->context, slot, word_off, raw, raw_words);
		if (ret == -ENXIO)
			return 0;
		if (ret == -ENODEV)
			return -ENODEV;
		if (ret)
			return -F3RP70_M3DEV_ERR_INTERNAL;

		word_off += in_words;
		src += in_words;
		rem_bits -= chunk_bits;
	}
	return 0;
}

static int f3rp70_m3dev_shared_xfer_relays(const struct f3rp70_m3dev_shared_layout *layout,
					   const struct f3rp70_m3dev_shared_io *io,
					   s32 no, u32 total_bits,
					   u16 *out, const u16 *in)
{
	const struct f3rp70_m3dev_shared_entry *dtbl;
	u32 start, terminal;
	unsigned int i;
	int ret;

	if (!layout || !io || !io->read16 || (in && !io->write16))
		return -EINVAL;

	ret = f3rp70_m3dev_shared_select_table(layout->rel,
					       F3RP70_M3DEV_COM_MAX_RELAYS,
					       F3RP70_M3DEV_EXCOM_MAX_RELAYS,
					       no, total_bits,
					       &dtbl, &start, &terminal);
	if (ret)
		return ret;

	for (i = 0; i < F3RP70_M3DEV_SHARED_SLOTS; i++) {
		u32 top, end, word_off, sft, bits;

		if (!dtbl[i].num)
			continue;
		top = dtbl[i].pos - 1U;
		end = top + dtbl[i].num - 1U;
		if (start > end || terminal < top)
			continue;

		if (start >= top) {
			/*
			 * 4.14 compatibility: shared relay bit transfers cannot
			 * cross a CPU slot boundary when starting mid-word
			 * because each slot is addressed on 16-bit CRA word
			 * boundaries and subsequent slots align at bit 0.
			 */
			if ((start & F3RP70_M3DEV_WORD_BIT_MASK) &&
			    terminal > end)
				return -F3RP70_M3DEV_ERR_BOUNDARY;
			word_off = dtbl[i].word_offset +
				   (start - top) / F3RP70_M3DEV_WORD_BITS;
			sft = start & F3RP70_M3DEV_WORD_BIT_MASK;
			bits = terminal <= end ? total_bits : end - start + 1U;
		} else {
			word_off = dtbl[i].word_offset;
			sft = top & F3RP70_M3DEV_WORD_BIT_MASK;
			bits = terminal <= end ? terminal - top + 1U :
						 dtbl[i].num;
		}

		if (in) {
			ret = f3rp70_m3dev_shared_write_bits_slot(io, i + 1U,
								  word_off, sft,
								  bits, in);
			if (ret)
				return ret;
			in += bits / F3RP70_M3DEV_WORD_BITS;
		} else {
			ret = f3rp70_m3dev_shared_read_bits_slot(io, i + 1U,
								 word_off, sft,
								 bits, out);
			if (ret)
				return ret;
			out += bits / F3RP70_M3DEV_WORD_BITS;
		}
	}
	return 0;
}

int f3rp70_m3dev_shared_read_relay(const struct f3rp70_m3dev_shared_layout *layout,
				   const struct f3rp70_m3dev_shared_io *io,
				   s32 no, s32 num, u16 *out)
{
	if (!out)
		return -EINVAL;
	if (num < 1 || (u32)num > F3RP70_M3DEV_COM_MAX_RELAY_WORDS)
		return -F3RP70_M3DEV_ERR_INVALID_NUMBER;
	return f3rp70_m3dev_shared_xfer_relays(layout, io, no,
					       (u32)num *
					       F3RP70_M3DEV_WORD_BITS,
					       out, NULL);
}

int f3rp70_m3dev_shared_write_relay(const struct f3rp70_m3dev_shared_layout *layout,
				    const struct f3rp70_m3dev_shared_io *io,
				    s32 no, s32 num, const u16 *in)
{
	if (!in)
		return -EINVAL;
	if (num < 1 || (u32)num > F3RP70_M3DEV_COM_MAX_RELAY_WORDS)
		return -F3RP70_M3DEV_ERR_INVALID_NUMBER;
	return f3rp70_m3dev_shared_xfer_relays(layout, io, no,
					       (u32)num *
					       F3RP70_M3DEV_WORD_BITS,
					       NULL, in);
}

int f3rp70_m3dev_shared_read_relay_b(const struct f3rp70_m3dev_shared_layout *layout,
				     const struct f3rp70_m3dev_shared_io *io,
				     s32 no, s32 num, u8 *out)
{
	u16 packed[F3RP70_M3DEV_COM_MAX_RELAY_WORDS];
	u32 i;
	int ret;

	if (!out)
		return -EINVAL;
	if (num < 1 || (u32)num > F3RP70_M3DEV_COM_MAX_RELAYS)
		return -F3RP70_M3DEV_ERR_INVALID_NUMBER;

	memset(packed, 0, sizeof(packed));
	ret = f3rp70_m3dev_shared_xfer_relays(layout, io, no, (u32)num,
					      packed, NULL);
	if (ret)
		return ret;

	for (i = 0; i < (u32)num; i++)
		out[i] = (u8)((packed[i / F3RP70_M3DEV_WORD_BITS] >>
			       (i & F3RP70_M3DEV_WORD_BIT_MASK)) & 1U);
	return 0;
}

int f3rp70_m3dev_shared_write_relay_b(const struct f3rp70_m3dev_shared_layout *layout,
				      const struct f3rp70_m3dev_shared_io *io,
				      s32 no, s32 num, const u8 *in)
{
	u16 packed[F3RP70_M3DEV_COM_MAX_RELAY_WORDS];
	u32 i;

	if (!in)
		return -EINVAL;
	if (num < 1 || (u32)num > F3RP70_M3DEV_COM_MAX_RELAYS)
		return -F3RP70_M3DEV_ERR_INVALID_NUMBER;

	memset(packed, 0, sizeof(packed));
	for (i = 0; i < (u32)num; i++) {
		if (in[i])
			packed[i / F3RP70_M3DEV_WORD_BITS] |=
				(u16)(1U << (i & F3RP70_M3DEV_WORD_BIT_MASK));
	}
	return f3rp70_m3dev_shared_xfer_relays(layout, io, no, (u32)num,
					       NULL, packed);
}

static int f3rp70_m3dev_shared_xfer_regs(const struct f3rp70_m3dev_shared_layout *layout,
					 const struct f3rp70_m3dev_shared_io *io,
					 s32 no, s32 num,
					 u16 *out, const u16 *in)
{
	const struct f3rp70_m3dev_shared_entry *dtbl;
	u32 start, terminal;
	unsigned int i;
	int ret;

	if (!layout || !io || (in ? !io->write16 : !io->read16))
		return -EINVAL;
	if (num < 1 || (u32)num > F3RP70_M3DEV_EXCOM_MAX_REGS)
		return -F3RP70_M3DEV_ERR_INVALID_NUMBER;

	ret = f3rp70_m3dev_shared_select_table(layout->reg,
					       F3RP70_M3DEV_COM_MAX_REGS,
					       F3RP70_M3DEV_EXCOM_MAX_REGS,
					       no, (u32)num,
					       &dtbl, &start, &terminal);
	if (ret)
		return ret;

	for (i = 0; i < F3RP70_M3DEV_SHARED_SLOTS; i++) {
		u32 top, end, word_off, count;

		if (!dtbl[i].num)
			continue;
		top = dtbl[i].pos - 1U;
		end = top + dtbl[i].num - 1U;
		if (start > end || terminal < top)
			continue;

		if (start >= top) {
			word_off = dtbl[i].word_offset + (start - top);
			count = terminal <= end ? (u32)num : end - start + 1U;
		} else {
			word_off = dtbl[i].word_offset;
			count = terminal <= end ? terminal - top + 1U :
						  dtbl[i].num;
		}

		if (in) {
			ret = io->write16(io->context, i + 1U, word_off,
					  in, count);
			if (ret == -ENODEV)
				return -ENODEV;
			if (ret && ret != -ENXIO)
				return -F3RP70_M3DEV_ERR_INTERNAL;
			in += count;
		} else {
			ret = io->read16(io->context, i + 1U, word_off,
					 out, count);
			if (ret == -ENXIO)
				memset(out, 0, count * sizeof(*out));
			else if (ret == -ENODEV)
				return -ENODEV;
			else if (ret)
				return -F3RP70_M3DEV_ERR_INTERNAL;
			out += count;
		}
	}
	return 0;
}

int f3rp70_m3dev_shared_read_reg(const struct f3rp70_m3dev_shared_layout *layout,
				 const struct f3rp70_m3dev_shared_io *io,
				 s32 no, s32 num, u16 *out)
{
	if (!out)
		return -EINVAL;
	return f3rp70_m3dev_shared_xfer_regs(layout, io, no, num, out, NULL);
}

int f3rp70_m3dev_shared_write_reg(const struct f3rp70_m3dev_shared_layout *layout,
				  const struct f3rp70_m3dev_shared_io *io,
				  s32 no, s32 num, const u16 *in)
{
	if (!in)
		return -EINVAL;
	return f3rp70_m3dev_shared_xfer_regs(layout, io, no, num, NULL, in);
}
