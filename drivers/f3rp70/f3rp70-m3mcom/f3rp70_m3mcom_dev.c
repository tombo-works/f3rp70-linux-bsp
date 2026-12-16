// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2014-2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

#ifdef __KERNEL__
#include <linux/string.h>
#else
#include <string.h>
#endif

#include "f3rp70_m3mcom_dev.h"

/* Per-command item limits matching 4.14 f3rp7x_mcom.c. */
#define F3RP70_M3MCOM_DEV_RW_MAX_BIT	256U
#define F3RP70_M3MCOM_DEV_RW_MAX_WORD	256U
#define F3RP70_M3MCOM_DEV_RW_MAX_LONG	128U
#define F3RP70_M3MCOM_DEV_RR_MAX	128U
#define F3RP70_M3MCOM_DEV_RW_R_MAX	64U
#define F3RP70_M3MCOM_DEV_FW_MAX	256U
/*
 * Large R/W word limits derived from 1024-byte M-command frame capacity:
 *   LR_MAX = (1024 - 20B res hdr) / 2 = 502 words
 *   LW_MAX = (1024 - 18B req hdr - 10B dev rw hdr) / 2 = 498 words
 */
#define F3RP70_M3MCOM_DEV_LR_MAX \
	((F3RP70_M3MCOM_FRAME_MAX - F3RP70_M3MCOM_RES_HDR_BYTES) / \
	 F3RP70_M3MCOM_WORD_BYTES)
#define F3RP70_M3MCOM_DEV_LW_MAX \
	((F3RP70_M3MCOM_FRAME_MAX - F3RP70_M3MCOM_REQ_HDR_BYTES - \
	  F3RP70_M3MCOM_DEV_RW_HDR_BYTES) / F3RP70_M3MCOM_WORD_BYTES)
#define F3RP70_M3MCOM_DEV_SETADD_MAX	32U

/* Special relay M197..M200 reflect CPU slot 1..4 presence. */
#define F3RP70_M3MCOM_DEV_SPEC_CPU1_NO	197U
#define F3RP70_M3MCOM_DEV_DIO_MAX_BITS	64U
#define F3RP70_M3MCOM_DEV_DIO_MAX_WORDS	4U
#define F3RP70_M3MCOM_DEV_DIO_UNIT_DIV	10000U
#define F3RP70_M3MCOM_DEV_DIO_SLOT_DIV	100U
#define F3RP70_M3MCOM_DEV_BITS_PER_WORD	16U
#define F3RP70_M3MCOM_DEV_BITS_PER_LONG	32U

/* Wire payload offsets inside 26-* and 31-01 request bodies. */
#define F3RP70_M3MCOM_DEV_OFF_ACCTYPE	0U
#define F3RP70_M3MCOM_DEV_OFF_DATANUM	2U
#define F3RP70_M3MCOM_DEV_OFF_DEVTYPE	4U
#define F3RP70_M3MCOM_DEV_OFF_ADDR	6U
#define F3RP70_M3MCOM_DEV_OFF_DATA	10U
#define F3RP70_M3MCOM_DEV_HDR_BYTES	4U
#define F3RP70_M3MCOM_DEV_FILL_W_BYTES	12U
#define F3RP70_M3MCOM_DEV_FILL_L_BYTES	14U
#define F3RP70_M3MCOM_DEV_RAND_RD_ENT	6U
#define F3RP70_M3MCOM_DEV_RAND_WR_W_ENT	8U
#define F3RP70_M3MCOM_DEV_RAND_WR_L_ENT	10U
#define F3RP70_M3MCOM_DEV_ENT_ADDR_OFF	2U
#define F3RP70_M3MCOM_DEV_ENT_VAL_OFF	6U
#define F3RP70_M3MCOM_DEV_SETADD_HDR	2U
#define F3RP70_M3MCOM_DEV_SETADD_ENT	6U

/*
 * Legacy 32-bit M-command data payloads use WORDSWAP (high 16-bit word first,
 * low 16-bit word second) on the 16-bit PLC bus.
 */
static void f3rp70_m3mcom_dev_swap_longs(u16 *words, unsigned int longs)
{
	unsigned int i;

	for (i = 0; i < longs; i++) {
		u16 tmp = words[2U * i];

		words[2U * i] = words[2U * i + 1U];
		words[2U * i + 1U] = tmp;
	}
}

static void f3rp70_m3mcom_dev_pack_bits(const u8 *bits, unsigned int num,
					u16 *out)
{
	unsigned int wnum = f3rp70_m3mcom_cmd_bits_to_words(num);
	unsigned int i, j;

	for (i = 0; i < wnum; i++) {
		u16 w = 0;

		for (j = 0; j < F3RP70_M3MCOM_DEV_BITS_PER_WORD; j++) {
			unsigned int idx =
				i * F3RP70_M3MCOM_DEV_BITS_PER_WORD + j;

			if (idx < num && bits[idx])
				w |= (u16)(1U << j);
		}
		out[i] = w;
	}
}

static void f3rp70_m3mcom_dev_unpack_bits(const u16 *in, unsigned int num,
					  u8 *bits)
{
	unsigned int wnum = f3rp70_m3mcom_cmd_bits_to_words(num);
	unsigned int i, j;

	for (i = 0; i < wnum; i++) {
		for (j = 0; j < F3RP70_M3MCOM_DEV_BITS_PER_WORD; j++) {
			unsigned int idx =
				i * F3RP70_M3MCOM_DEV_BITS_PER_WORD + j;

			if (idx < num)
				bits[idx] = (in[i] & (1U << j)) ? 1U : 0U;
		}
	}
}

static u16 f3rp70_m3mcom_dev_io_err(int ret)
{
	if (ret == F3RP70_M3MCOM_IO_ERR_NO_MODULE)
		return F3RP70_M3MCOM_MCMD_ERR_NO_MODULE;
	if (ret == F3RP70_M3MCOM_IO_ERR_BAD_PARAM)
		return F3RP70_M3MCOM_MCMD_ERR_BAD_DEVICE;
	return F3RP70_M3MCOM_MCMD_ERR_BAD_PARAM;
}

/*
 * Read X (input) or Y (output readback) relays from a DIO module slot.
 *
 * 4.14 compatibility notes:
 * - Device number encodes UUSSPP (unit 0..7, slot 1..16, 1-based bit pos 1..64).
 * - On mixed I/O modules, inputs occupy words [0 .. input_bytes/2 - 1] (2 bytes
 *   per 16-bit input word) and outputs follow at [input_bytes/2 .. +output_bytes/4 - 1]
 *   (4 bytes per 16-bit output word because each output register is [data, mask]).
 * - Reads extending beyond the module's populated words are zero-filled rather
 *   than rejected (matching 4.14 f3rp7x_io.c readM3InputRelay/readM3OutputRelay).
 */
static void f3rp70_m3mcom_dev_decode_dio(u32 devno, unsigned int *unit,
					 unsigned int *slot, unsigned int *pos)
{
	*unit = devno / F3RP70_M3MCOM_DEV_DIO_UNIT_DIV;
	*slot = (devno / F3RP70_M3MCOM_DEV_DIO_SLOT_DIV) %
		F3RP70_M3MCOM_DEV_DIO_SLOT_DIV;
	*pos = devno % F3RP70_M3MCOM_DEV_DIO_SLOT_DIV;
}

static u16 f3rp70_m3mcom_dev_read_dio(const struct f3rp70_m3mcom_ops *ops,
				      bool is_output, u32 devno,
				      unsigned int bits, u16 *out)
{
	struct f3rp70_m3mcom_mod_info mod;
	/* +1 sentinel word holds shifted overflow when bit-unaligned spans 5 words. */
	u16 raw[F3RP70_M3MCOM_DEV_DIO_MAX_WORDS + 1U];
	unsigned int unit, slot, pos;
	unsigned int top_bit, last_bit, top_word, last_word, shift, over;
	unsigned int in_words, limit_words, word_num, out_words, i;
	int ret;

	f3rp70_m3mcom_dev_decode_dio(devno, &unit, &slot, &pos);
	if (unit >= F3RP70_M3MCOM_UNITS || slot < 1U ||
	    slot > F3RP70_M3MCOM_SLOTS)
		return F3RP70_M3MCOM_MCMD_ERR_BAD_PARAM;

	/*
	 * 4.14 validation order: verify module presence (0x8101) before point
	 * range (0xc101) so empty-slot DIO accesses return NO_MODULE.
	 */
	if (!ops->read_module)
		return F3RP70_M3MCOM_MCMD_ERR_NO_MODULE;
	ret = ops->read_module(ops->context, unit, slot, &mod);
	if (ret || !mod.name)
		return F3RP70_M3MCOM_MCMD_ERR_NO_MODULE;
	if (!pos || pos > F3RP70_M3MCOM_DEV_DIO_MAX_BITS || !bits)
		return F3RP70_M3MCOM_MCMD_ERR_BAD_DEVICE;

	in_words = mod.input_bytes / F3RP70_M3MCOM_MOD_IN_B_PER_W;
	if (!is_output) {
		if (!mod.input_bytes)
			return F3RP70_M3MCOM_MCMD_ERR_BAD_PARAM;
		limit_words = in_words;
	} else {
		if (!mod.output_bytes)
			return F3RP70_M3MCOM_MCMD_ERR_BAD_PARAM;
		limit_words = in_words +
			      mod.output_bytes / F3RP70_M3MCOM_MOD_OUT_B_PER_W;
	}

	top_bit = pos - 1U;
	last_bit = top_bit + bits - 1U;
	top_word = top_bit >> 4;
	last_word = last_bit >> 4;
	word_num = last_word - top_word + 1U;
	out_words = f3rp70_m3mcom_cmd_bits_to_words(bits);
	memset(out, 0, out_words * sizeof(*out));

	if (last_word >= limit_words) {
		if (top_word >= limit_words)
			return 0;
		word_num = limit_words - top_word;
	}
	if (is_output && top_word < in_words)
		return F3RP70_M3MCOM_MCMD_ERR_BAD_DEVICE;
	if (word_num > F3RP70_M3MCOM_DEV_DIO_MAX_WORDS)
		return F3RP70_M3MCOM_MCMD_ERR_BAD_DEVICE;

	memset(raw, 0, sizeof(raw));
	if (!is_output) {
		if (!ops->read_io_input)
			return F3RP70_M3MCOM_MCMD_ERR_NO_MODULE;
		ret = ops->read_io_input(ops->context, unit, slot,
					 top_word + 1U, word_num, raw);
	} else {
		if (!ops->read_io_output)
			return F3RP70_M3MCOM_MCMD_ERR_NO_MODULE;
		ret = ops->read_io_output(ops->context, unit, slot,
					  (top_word - in_words) + 1U,
					  word_num, raw);
	}
	if (ret)
		return f3rp70_m3mcom_dev_io_err(ret);

	shift = top_bit & 0x0fU;
	for (i = 0; i < out_words && i < word_num; i++) {
		if (shift)
			out[i] = (u16)((raw[i] >> shift) |
				       (raw[i + 1U] <<
					(F3RP70_M3MCOM_DEV_BITS_PER_WORD -
					 shift)));
		else
			out[i] = raw[i];
	}
	over = (F3RP70_M3MCOM_DEV_BITS_PER_WORD - (bits & 0x0fU)) & 0x0fU;
	if (out_words > 0 && out_words <= word_num)
		out[out_words - 1U] =
			(u16)(((u16)(out[out_words - 1U] << over)) >> over);
	return 0;
}

/*
 * Write Y (output) relays with bit-level shift and hardware write-masking so
 * unaddressed points in the first/last 16-bit output word remain untouched.
 */
static u16 f3rp70_m3mcom_dev_write_do(const struct f3rp70_m3mcom_ops *ops,
				      u32 devno, unsigned int bits,
				      bool swap_longs, const u16 *in)
{
	struct f3rp70_m3mcom_mod_info mod;
	/* +1 leading sentinel word absorbs bits shifted across a 16-bit boundary. */
	u16 shifted[F3RP70_M3MCOM_DEV_DIO_MAX_WORDS + 1U];
	u16 data[F3RP70_M3MCOM_DEV_DIO_MAX_WORDS];
	u16 mask[F3RP70_M3MCOM_DEV_DIO_MAX_WORDS];
	unsigned int unit, slot, pos;
	unsigned int top_bit, last_bit, top_word, last_word, word_num;
	unsigned int in_words, out_words, shift, over, in_words_cnt, i;
	int ret;

	f3rp70_m3mcom_dev_decode_dio(devno, &unit, &slot, &pos);
	if (unit >= F3RP70_M3MCOM_UNITS || slot < 1U ||
	    slot > F3RP70_M3MCOM_SLOTS)
		return F3RP70_M3MCOM_MCMD_ERR_BAD_PARAM;

	/* Verify module presence (0x8101) before point range (0xc101). */
	if (!ops->read_module || !ops->write_io_output)
		return F3RP70_M3MCOM_MCMD_ERR_NO_MODULE;
	ret = ops->read_module(ops->context, unit, slot, &mod);
	if (ret || !mod.name)
		return F3RP70_M3MCOM_MCMD_ERR_NO_MODULE;
	if (!pos || pos > F3RP70_M3MCOM_DEV_DIO_MAX_BITS || !bits ||
	    bits > F3RP70_M3MCOM_DEV_DIO_MAX_BITS)
		return F3RP70_M3MCOM_MCMD_ERR_BAD_DEVICE;
	if (!mod.output_bytes)
		return F3RP70_M3MCOM_MCMD_ERR_BAD_PARAM;

	in_words = mod.input_bytes / F3RP70_M3MCOM_MOD_IN_B_PER_W;
	out_words = mod.output_bytes / F3RP70_M3MCOM_MOD_OUT_B_PER_W;
	top_bit = pos - 1U;
	last_bit = top_bit + bits - 1U;
	top_word = top_bit >> 4;
	last_word = last_bit >> 4;
	word_num = last_word - top_word + 1U;
	if (top_word < in_words || last_word >= in_words + out_words ||
	    word_num > F3RP70_M3MCOM_DEV_DIO_MAX_WORDS)
		return F3RP70_M3MCOM_MCMD_ERR_BAD_DEVICE;

	memset(shifted, 0, sizeof(shifted));
	in_words_cnt = f3rp70_m3mcom_cmd_bits_to_words(bits);
	memcpy(&shifted[1], in, in_words_cnt * sizeof(*in));
	if (swap_longs)
		f3rp70_m3mcom_dev_swap_longs(&shifted[1], in_words_cnt / 2U);

	shift = top_bit & 0x0fU;
	for (i = 0; i < word_num; i++) {
		if (shift)
			data[i] = (u16)((shifted[i] >>
					 (F3RP70_M3MCOM_DEV_BITS_PER_WORD -
					  shift)) |
					(shifted[i + 1U] << shift));
		else
			data[i] = shifted[i + 1U];
		mask[i] = 0xffffU;
	}
	mask[0] = (u16)(mask[0] << shift);
	over = (F3RP70_M3MCOM_DEV_BITS_PER_WORD -
		((last_bit + 1U) & 0x0fU)) & 0x0fU;
	mask[word_num - 1U] &= (u16)(0xffffU >> over);

	ret = ops->write_io_output(ops->context, unit, slot,
				   (top_word - in_words) + 1U,
				   word_num, data, mask);
	return ret ? f3rp70_m3mcom_dev_io_err(ret) : 0;
}

static u16 f3rp70_m3mcom_dev_read_spec(const struct f3rp70_m3mcom_ops *ops,
				       u16 acctype, u32 devno, u16 num,
				       u16 *out)
{
	struct f3rp70_m3mcom_mod_info mod;
	unsigned int bits, words, i;

	if (!devno)
		return F3RP70_M3MCOM_MCMD_ERR_BAD_PARAM;
	if (acctype == F3RP70_M3MCOM_ACC_BIT)
		bits = num;
	else if (acctype == F3RP70_M3MCOM_ACC_WORD)
		bits = (unsigned int)num * F3RP70_M3MCOM_DEV_BITS_PER_WORD;
	else if (acctype == F3RP70_M3MCOM_ACC_LONG)
		bits = (unsigned int)num * F3RP70_M3MCOM_DEV_BITS_PER_LONG;
	else
		return F3RP70_M3MCOM_MCMD_ERR_BAD_ACCTYPE;

	words = f3rp70_m3mcom_cmd_bits_to_words(bits);
	memset(out, 0, words * sizeof(*out));
	for (i = 0; i < F3RP70_M3MCOM_CPU_SLOTS; i++) {
		u32 no = F3RP70_M3MCOM_DEV_SPEC_CPU1_NO + i;

		if (devno <= no &&
		    (unsigned long long)devno + bits - 1ULL >= no &&
		    ops->read_module &&
		    !ops->read_module(ops->context, 0, i + 1U, &mod) &&
		    (mod.type & F3RP70_M3MCOM_TYP_CPU_MASK) ==
		    F3RP70_M3MCOM_TYP_CPU) {
			unsigned int bit = no - devno;

			out[bit >> 4] |= (u16)(1U << (bit & 0x0fU));
		}
	}
	if (acctype == F3RP70_M3MCOM_ACC_LONG)
		f3rp70_m3mcom_dev_swap_longs(out, num);
	return 0;
}

static u16 f3rp70_m3mcom_dev_resolve_m3dev(u8 devtype,
					   enum f3rp70_m3mcom_dev_space *space,
					   bool *is_reg)
{
	*is_reg = false;
	switch (devtype) {
	case F3RP70_M3MCOM_DEV_I:
		*space = F3RP70_M3MCOM_SPACE_INTERNAL;
		return 0;
	case F3RP70_M3MCOM_DEV_E:
		*space = F3RP70_M3MCOM_SPACE_COM;
		return 0;
	case F3RP70_M3MCOM_DEV_L:
		*space = F3RP70_M3MCOM_SPACE_LINK;
		return 0;
	case F3RP70_M3MCOM_DEV_D:
		*space = F3RP70_M3MCOM_SPACE_INTERNAL;
		*is_reg = true;
		return 0;
	case F3RP70_M3MCOM_DEV_R:
		*space = F3RP70_M3MCOM_SPACE_COM;
		*is_reg = true;
		return 0;
	case F3RP70_M3MCOM_DEV_W:
		*space = F3RP70_M3MCOM_SPACE_LINK;
		*is_reg = true;
		return 0;
	default:
		return F3RP70_M3MCOM_MCMD_ERR_BAD_DEVICE;
	}
}

static u16 f3rp70_m3mcom_dev_read(const struct f3rp70_m3mcom_ops *ops,
				  struct f3rp70_m3mcom_cmd_work *work,
				  u16 acctype, u8 devtype, u32 devno,
				  u16 num, u16 *out)
{
	enum f3rp70_m3mcom_dev_space space;
	bool is_reg;
	u16 err;
	int ret;

	if (devtype == F3RP70_M3MCOM_DEV_X || devtype == F3RP70_M3MCOM_DEV_Y) {
		unsigned int bits;

		if (acctype == F3RP70_M3MCOM_ACC_BIT)
			bits = num;
		else if (acctype == F3RP70_M3MCOM_ACC_WORD)
			bits = (unsigned int)num * F3RP70_M3MCOM_DEV_BITS_PER_WORD;
		else if (acctype == F3RP70_M3MCOM_ACC_LONG)
			bits = (unsigned int)num * F3RP70_M3MCOM_DEV_BITS_PER_LONG;
		else
			return F3RP70_M3MCOM_MCMD_ERR_BAD_ACCTYPE;

		err = f3rp70_m3mcom_dev_read_dio(ops,
						 devtype == F3RP70_M3MCOM_DEV_Y,
						 devno, bits, out);
		if (!err && acctype == F3RP70_M3MCOM_ACC_LONG)
			f3rp70_m3mcom_dev_swap_longs(out, num);
		return err;
	}
	if (devtype == F3RP70_M3MCOM_DEV_M)
		return f3rp70_m3mcom_dev_read_spec(ops, acctype, devno,
						   num, out);

	err = f3rp70_m3mcom_dev_resolve_m3dev(devtype, &space, &is_reg);
	if (err)
		return err;

	if (!is_reg && acctype == F3RP70_M3MCOM_ACC_BIT) {
		if (!ops->read_dev_bits)
			return F3RP70_M3MCOM_MCMD_ERR_BAD_PARAM;
		ret = ops->read_dev_bits(ops->context, space, (s32)devno, num,
					 work->bits);
		if (ret)
			return F3RP70_M3MCOM_MCMD_ERR_BAD_PARAM;
		f3rp70_m3mcom_dev_pack_bits(work->bits, num, out);
		return 0;
	}
	if (acctype != F3RP70_M3MCOM_ACC_WORD &&
	    acctype != F3RP70_M3MCOM_ACC_LONG)
		return F3RP70_M3MCOM_MCMD_ERR_BAD_ACCTYPE;
	if (!ops->read_dev_words)
		return F3RP70_M3MCOM_MCMD_ERR_BAD_PARAM;

	ret = ops->read_dev_words(ops->context, space, is_reg, (s32)devno,
				  acctype == F3RP70_M3MCOM_ACC_LONG ?
				  (s32)num * 2 : num, out);
	if (!ret && acctype == F3RP70_M3MCOM_ACC_LONG)
		f3rp70_m3mcom_dev_swap_longs(out, num);
	return ret ? F3RP70_M3MCOM_MCMD_ERR_BAD_PARAM : 0;
}

static u16 f3rp70_m3mcom_dev_write(const struct f3rp70_m3mcom_ops *ops,
				   struct f3rp70_m3mcom_cmd_work *work,
				   u16 acctype, u8 devtype, u32 devno,
				   u16 num, const u16 *in)
{
	enum f3rp70_m3mcom_dev_space space;
	const u16 *src = in;
	bool is_reg;
	u16 err;
	int ret;

	if (devtype == F3RP70_M3MCOM_DEV_Y) {
		if (acctype == F3RP70_M3MCOM_ACC_BIT)
			return f3rp70_m3mcom_dev_write_do(ops, devno, num,
							  false, in);
		if (acctype == F3RP70_M3MCOM_ACC_WORD)
			return f3rp70_m3mcom_dev_write_do(ops, devno,
							  (unsigned int)num *
							  F3RP70_M3MCOM_DEV_BITS_PER_WORD,
							  false, in);
		if (acctype == F3RP70_M3MCOM_ACC_LONG)
			return f3rp70_m3mcom_dev_write_do(ops, devno,
							  (unsigned int)num *
							  F3RP70_M3MCOM_DEV_BITS_PER_LONG,
							  true, in);
		return F3RP70_M3MCOM_MCMD_ERR_BAD_ACCTYPE;
	}

	err = f3rp70_m3mcom_dev_resolve_m3dev(devtype, &space, &is_reg);
	if (err)
		return err;

	if (!is_reg && acctype == F3RP70_M3MCOM_ACC_BIT) {
		if (!devno || !ops->write_dev_bits)
			return F3RP70_M3MCOM_MCMD_ERR_BAD_PARAM;
		f3rp70_m3mcom_dev_unpack_bits(in, num, work->bits);
		ret = ops->write_dev_bits(ops->context, space, (s32)devno, num,
					  work->bits);
		return ret ? F3RP70_M3MCOM_MCMD_ERR_BAD_PARAM : 0;
	}
	if (acctype != F3RP70_M3MCOM_ACC_WORD &&
	    acctype != F3RP70_M3MCOM_ACC_LONG)
		return F3RP70_M3MCOM_MCMD_ERR_BAD_ACCTYPE;
	if (!ops->write_dev_words)
		return F3RP70_M3MCOM_MCMD_ERR_BAD_PARAM;

	if (acctype == F3RP70_M3MCOM_ACC_LONG) {
		memcpy(work->words, in, (size_t)num * F3RP70_M3MCOM_LONG_BYTES);
		f3rp70_m3mcom_dev_swap_longs(work->words, num);
		src = work->words;
	}
	ret = ops->write_dev_words(ops->context, space, is_reg, (s32)devno,
				   acctype == F3RP70_M3MCOM_ACC_LONG ?
				   (s32)num * 2 : num, src);
	return ret ? F3RP70_M3MCOM_MCMD_ERR_BAD_PARAM : 0;
}

/* Large word R/W (26-09/26-0a) requires 16-point alignment for relay devices. */
static bool f3rp70_m3mcom_dev_relay_boundary_ok(u8 devtype, u32 adr)
{
	switch (devtype) {
	case F3RP70_M3MCOM_DEV_X:
	case F3RP70_M3MCOM_DEV_Y:
		return ((adr % F3RP70_M3MCOM_DEV_DIO_SLOT_DIV) %
			F3RP70_M3MCOM_DEV_BITS_PER_WORD) == 1U;
	case F3RP70_M3MCOM_DEV_I:
	case F3RP70_M3MCOM_DEV_E:
	case F3RP70_M3MCOM_DEV_M:
	case F3RP70_M3MCOM_DEV_L:
	case F3RP70_M3MCOM_DEV_H_RELAY:
		/*
		 * 4.14 checks 16-point alignment before rejecting unsupported
		 * H relays, so unaligned H returns BAD_PARAM before BAD_DEVICE.
		 */
		return (adr % F3RP70_M3MCOM_DEV_BITS_PER_WORD) == 1U;
	default:
		return true;
	}
}

static u16 f3rp70_m3mcom_dev_handle_rw(const struct f3rp70_m3mcom_ops *ops,
				       struct f3rp70_m3mcom_cmd_work *work,
				       u8 sub, u16 acctype, u16 datanum,
				       const u8 *rq, u16 rq_size,
				       u8 *rp, u16 *res_size)
{
	u8 devtype;
	u32 adr, bsize;
	u16 err;

	if (!datanum)
		return F3RP70_M3MCOM_MCMD_ERR_BAD_PARAM;
	if (acctype == F3RP70_M3MCOM_ACC_BIT) {
		if (datanum > F3RP70_M3MCOM_DEV_RW_MAX_BIT)
			return F3RP70_M3MCOM_MCMD_ERR_BAD_PARAM;
		bsize = f3rp70_m3mcom_cmd_bits_to_words(datanum) *
			F3RP70_M3MCOM_WORD_BYTES;
	} else if (acctype == F3RP70_M3MCOM_ACC_WORD) {
		if (datanum > F3RP70_M3MCOM_DEV_RW_MAX_WORD)
			return F3RP70_M3MCOM_MCMD_ERR_BAD_PARAM;
		bsize = (u32)datanum * F3RP70_M3MCOM_WORD_BYTES;
	} else if (acctype == F3RP70_M3MCOM_ACC_LONG) {
		if (datanum > F3RP70_M3MCOM_DEV_RW_MAX_LONG)
			return F3RP70_M3MCOM_MCMD_ERR_BAD_PARAM;
		bsize = (u32)datanum * F3RP70_M3MCOM_LONG_BYTES;
	} else {
		return F3RP70_M3MCOM_MCMD_ERR_BAD_PARAM;
	}
	if (sub == F3RP70_M3MCOM_SUB_DEV_WRITE &&
	    rq_size != F3RP70_M3MCOM_DEV_RW_HDR_BYTES + bsize)
		return F3RP70_M3MCOM_MCMD_ERR_BAD_PARAM;
	if (rq_size < F3RP70_M3MCOM_DEV_RW_HDR_BYTES)
		return F3RP70_M3MCOM_MCMD_ERR_BAD_PARAM;

	devtype = rq[F3RP70_M3MCOM_DEV_OFF_DEVTYPE];
	adr = f3rp70_m3mcom_cmd_get_u32_ws(rq + F3RP70_M3MCOM_DEV_OFF_ADDR);
	if (sub == F3RP70_M3MCOM_SUB_DEV_READ) {
		err = f3rp70_m3mcom_dev_read(ops, work, acctype, devtype, adr,
					     datanum, work->xfer);
		if (err)
			return err;
		memcpy(rp, work->xfer, bsize);
		*res_size = (u16)(F3RP70_M3MCOM_ERR_CODE_BYTES + bsize);
		return 0;
	}
	memcpy(work->xfer, rq + F3RP70_M3MCOM_DEV_OFF_DATA, bsize);
	return f3rp70_m3mcom_dev_write(ops, work, acctype, devtype, adr,
				       datanum, work->xfer);
}

static u16 f3rp70_m3mcom_dev_handle_rand_read(const struct f3rp70_m3mcom_ops *ops,
					      struct f3rp70_m3mcom_cmd_work *work,
					      u16 acctype, u16 datanum,
					      const u8 *rq, u16 rq_size,
					      u8 *rp, u16 *res_size)
{
	unsigned int step, i;
	u16 err;

	if (!datanum || datanum > F3RP70_M3MCOM_DEV_RR_MAX ||
	    rq_size != datanum * F3RP70_M3MCOM_DEV_RAND_RD_ENT +
		       F3RP70_M3MCOM_DEV_HDR_BYTES)
		return F3RP70_M3MCOM_MCMD_ERR_BAD_PARAM;
	if (acctype != F3RP70_M3MCOM_ACC_BIT &&
	    acctype != F3RP70_M3MCOM_ACC_WORD &&
	    acctype != F3RP70_M3MCOM_ACC_LONG)
		return F3RP70_M3MCOM_MCMD_ERR_BAD_PARAM;

	step = acctype == F3RP70_M3MCOM_ACC_LONG ?
	       F3RP70_M3MCOM_LONG_BYTES : F3RP70_M3MCOM_WORD_BYTES;
	for (i = 0; i < datanum; i++) {
		u16 elem[2] = { 0, 0 };
		const u8 *ent = rq + F3RP70_M3MCOM_DEV_HDR_BYTES +
				i * F3RP70_M3MCOM_DEV_RAND_RD_ENT;

		err = f3rp70_m3mcom_dev_read(ops, work, acctype, ent[0],
					     f3rp70_m3mcom_cmd_get_u32_ws(ent +
					     F3RP70_M3MCOM_DEV_ENT_ADDR_OFF),
					     1U, elem);
		if (err)
			return err;
		memcpy(rp + i * step, elem, step);
	}
	*res_size = (u16)(F3RP70_M3MCOM_ERR_CODE_BYTES + datanum * step);
	return 0;
}

static u16 f3rp70_m3mcom_dev_handle_rand_write(const struct f3rp70_m3mcom_ops *ops,
					       struct f3rp70_m3mcom_cmd_work *work,
					       u16 acctype, u16 datanum,
					       const u8 *rq, u16 rq_size)
{
	unsigned int ent_bytes, i;
	u16 err;

	if (!datanum || datanum > F3RP70_M3MCOM_DEV_RW_R_MAX)
		return F3RP70_M3MCOM_MCMD_ERR_BAD_PARAM;
	if (acctype == F3RP70_M3MCOM_ACC_BIT ||
	    acctype == F3RP70_M3MCOM_ACC_WORD)
		ent_bytes = F3RP70_M3MCOM_DEV_RAND_WR_W_ENT;
	else if (acctype == F3RP70_M3MCOM_ACC_LONG)
		ent_bytes = F3RP70_M3MCOM_DEV_RAND_WR_L_ENT;
	else
		return F3RP70_M3MCOM_MCMD_ERR_BAD_PARAM;
	if (rq_size != datanum * ent_bytes + F3RP70_M3MCOM_DEV_HDR_BYTES)
		return F3RP70_M3MCOM_MCMD_ERR_BAD_PARAM;

	for (i = 0; i < datanum; i++) {
		u16 elem[2] = { 0, 0 };
		const u8 *ent = rq + F3RP70_M3MCOM_DEV_HDR_BYTES +
				i * ent_bytes;

		memcpy(elem, ent + F3RP70_M3MCOM_DEV_ENT_VAL_OFF,
		       ent_bytes - F3RP70_M3MCOM_DEV_ENT_VAL_OFF);
		err = f3rp70_m3mcom_dev_write(ops, work, acctype, ent[0],
					      f3rp70_m3mcom_cmd_get_u32_ws(ent +
					      F3RP70_M3MCOM_DEV_ENT_ADDR_OFF),
					      1U, elem);
		if (err)
			return err;
	}
	return 0;
}

static u16 f3rp70_m3mcom_dev_handle_fill(const struct f3rp70_m3mcom_ops *ops,
					 struct f3rp70_m3mcom_cmd_work *work,
					 u16 acctype, u16 datanum,
					 const u8 *rq, u16 rq_size)
{
	u32 adr, i;
	u8 devtype;

	if (!datanum || datanum > F3RP70_M3MCOM_DEV_FW_MAX)
		return F3RP70_M3MCOM_MCMD_ERR_BAD_PARAM;
	if (acctype == F3RP70_M3MCOM_ACC_BIT) {
		u16 w;
		unsigned int wnum;

		if (rq_size != F3RP70_M3MCOM_DEV_FILL_W_BYTES)
			return F3RP70_M3MCOM_MCMD_ERR_BAD_PARAM;
		w = f3rp70_m3mcom_cmd_get_u16(rq + F3RP70_M3MCOM_DEV_OFF_DATA) ?
		    0xffffU : 0U;
		wnum = f3rp70_m3mcom_cmd_bits_to_words(datanum);
		for (i = 0; i < wnum; i++)
			work->xfer[i] = w;
	} else if (acctype == F3RP70_M3MCOM_ACC_WORD) {
		u16 w;

		if (rq_size != F3RP70_M3MCOM_DEV_FILL_W_BYTES)
			return F3RP70_M3MCOM_MCMD_ERR_BAD_PARAM;
		w = f3rp70_m3mcom_cmd_get_u16(rq + F3RP70_M3MCOM_DEV_OFF_DATA);
		for (i = 0; i < datanum; i++)
			work->xfer[i] = w;
	} else if (acctype == F3RP70_M3MCOM_ACC_LONG) {
		u16 lo, hi;

		if (rq_size != F3RP70_M3MCOM_DEV_FILL_L_BYTES)
			return F3RP70_M3MCOM_MCMD_ERR_BAD_PARAM;
		lo = f3rp70_m3mcom_cmd_get_u16(rq + F3RP70_M3MCOM_DEV_OFF_DATA);
		hi = f3rp70_m3mcom_cmd_get_u16(rq + F3RP70_M3MCOM_DEV_OFF_DATA +
					       F3RP70_M3MCOM_WORD_BYTES);
		for (i = 0; i < datanum; i++) {
			work->xfer[2U * i] = lo;
			work->xfer[2U * i + 1U] = hi;
		}
	} else {
		return F3RP70_M3MCOM_MCMD_ERR_BAD_PARAM;
	}
	devtype = rq[F3RP70_M3MCOM_DEV_OFF_DEVTYPE];
	adr = f3rp70_m3mcom_cmd_get_u32_ws(rq + F3RP70_M3MCOM_DEV_OFF_ADDR);
	return f3rp70_m3mcom_dev_write(ops, work, acctype, devtype, adr,
				       datanum, work->xfer);
}

static u16 f3rp70_m3mcom_dev_handle_large(const struct f3rp70_m3mcom_ops *ops,
					  struct f3rp70_m3mcom_cmd_work *work,
					  u8 sub, u16 acctype, u16 datanum,
					  const u8 *rq, u16 rq_size,
					  u8 *rp, u16 *res_size)
{
	u16 max_n = sub == F3RP70_M3MCOM_SUB_DEV_LARGE_READ ?
		    F3RP70_M3MCOM_DEV_LR_MAX : F3RP70_M3MCOM_DEV_LW_MAX;
	u8 devtype;
	u32 adr;
	u16 err;

	if (!datanum || datanum > max_n || acctype != F3RP70_M3MCOM_ACC_WORD)
		return F3RP70_M3MCOM_MCMD_ERR_BAD_PARAM;
	if (sub == F3RP70_M3MCOM_SUB_DEV_LARGE_WRITE &&
	    rq_size != F3RP70_M3MCOM_DEV_RW_HDR_BYTES +
		       (u32)datanum * F3RP70_M3MCOM_WORD_BYTES)
		return F3RP70_M3MCOM_MCMD_ERR_BAD_PARAM;
	if (rq_size < F3RP70_M3MCOM_DEV_RW_HDR_BYTES)
		return F3RP70_M3MCOM_MCMD_ERR_BAD_PARAM;
	devtype = rq[F3RP70_M3MCOM_DEV_OFF_DEVTYPE];
	adr = f3rp70_m3mcom_cmd_get_u32_ws(rq + F3RP70_M3MCOM_DEV_OFF_ADDR);
	if (!f3rp70_m3mcom_dev_relay_boundary_ok(devtype, adr))
		return F3RP70_M3MCOM_MCMD_ERR_BAD_PARAM;
	if (sub == F3RP70_M3MCOM_SUB_DEV_LARGE_READ) {
		err = f3rp70_m3mcom_dev_read(ops, work, acctype, devtype, adr,
					     datanum, work->words);
		if (err)
			return err;
		memcpy(rp, work->words,
		       (size_t)datanum * F3RP70_M3MCOM_WORD_BYTES);
		*res_size = (u16)(F3RP70_M3MCOM_ERR_CODE_BYTES +
				  datanum * F3RP70_M3MCOM_WORD_BYTES);
		return 0;
	}
	memcpy(work->words, rq + F3RP70_M3MCOM_DEV_OFF_DATA,
	       (size_t)datanum * F3RP70_M3MCOM_WORD_BYTES);
	return f3rp70_m3mcom_dev_write(ops, work, acctype, devtype, adr,
				       datanum, work->words);
}

u16 f3rp70_m3mcom_dev_handle(const struct f3rp70_m3mcom_ops *ops,
			     struct f3rp70_m3mcom_cmd_work *work,
			     u8 sub, const u8 *rq, u16 rq_size,
			     u8 *rp, u16 *res_size)
{
	u16 acctype, datanum;

	if (rq_size < F3RP70_M3MCOM_DEV_HDR_BYTES)
		return F3RP70_M3MCOM_MCMD_ERR_BAD_PARAM;
	acctype = f3rp70_m3mcom_cmd_get_u16(rq + F3RP70_M3MCOM_DEV_OFF_ACCTYPE);
	datanum = f3rp70_m3mcom_cmd_get_u16(rq + F3RP70_M3MCOM_DEV_OFF_DATANUM);

	switch (sub) {
	case F3RP70_M3MCOM_SUB_DEV_READ:
	case F3RP70_M3MCOM_SUB_DEV_WRITE:
		return f3rp70_m3mcom_dev_handle_rw(ops, work, sub, acctype,
						   datanum, rq, rq_size,
						   rp, res_size);
	case F3RP70_M3MCOM_SUB_DEV_RAND_READ:
		return f3rp70_m3mcom_dev_handle_rand_read(ops, work, acctype,
							  datanum, rq, rq_size,
							  rp, res_size);
	case F3RP70_M3MCOM_SUB_DEV_RAND_WRITE:
		return f3rp70_m3mcom_dev_handle_rand_write(ops, work, acctype,
							   datanum, rq, rq_size);
	case F3RP70_M3MCOM_SUB_DEV_FILL_WRITE:
		return f3rp70_m3mcom_dev_handle_fill(ops, work, acctype,
						     datanum, rq, rq_size);
	case F3RP70_M3MCOM_SUB_DEV_LARGE_READ:
	case F3RP70_M3MCOM_SUB_DEV_LARGE_WRITE:
		return f3rp70_m3mcom_dev_handle_large(ops, work, sub, acctype,
						      datanum, rq, rq_size,
						      rp, res_size);
	default:
		return F3RP70_M3MCOM_MCMD_ERR_BAD_CMD;
	}
}

u16 f3rp70_m3mcom_dev_handle_setadd(const struct f3rp70_m3mcom_ops *ops,
				    struct f3rp70_m3mcom_cmd_work *work,
				    const u8 *rq, u16 rq_size)
{
	u16 num, i;

	if (rq_size < F3RP70_M3MCOM_DEV_SETADD_HDR)
		return F3RP70_M3MCOM_MCMD_ERR_BAD_PARAM;
	num = f3rp70_m3mcom_cmd_get_u16(rq);
	if (!num || num > F3RP70_M3MCOM_DEV_SETADD_MAX ||
	    rq_size != num * F3RP70_M3MCOM_DEV_SETADD_ENT +
		       F3RP70_M3MCOM_DEV_SETADD_HDR)
		return F3RP70_M3MCOM_MCMD_ERR_BAD_PARAM;

	for (i = 0; i < num; i++) {
		const u8 *ent = rq + F3RP70_M3MCOM_DEV_SETADD_HDR +
				i * F3RP70_M3MCOM_DEV_SETADD_ENT;
		u16 val = ent[1] ? 1U : 0U;

		if (f3rp70_m3mcom_dev_write(ops, work, F3RP70_M3MCOM_ACC_BIT,
					    ent[0],
					    f3rp70_m3mcom_cmd_get_u32_ws(ent +
					    F3RP70_M3MCOM_DEV_ENT_ADDR_OFF),
					    1U, &val))
			return F3RP70_M3MCOM_MCMD_ERR_BAD_DEVICE;
	}
	return 0;
}
