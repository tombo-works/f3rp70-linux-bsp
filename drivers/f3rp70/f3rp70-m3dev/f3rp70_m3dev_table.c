// SPDX-License-Identifier: GPL-2.0-only
/* Copyright (C) 2026 Tombo Works */

#ifdef __KERNEL__
#include <linux/errno.h>
#include <linux/string.h>
#else
#include <errno.h>
#include <string.h>
#endif

#include "f3rp70_m3dev_table.h"
#include "f3rp70_m3dev_uapi.h"

#define F3RP70_M3DEV_CHUNK_BYTES	256U

int f3rp70_m3dev_table_validate_config(u32 location, u32 relay_bits,
				       u32 register_words,
				       struct f3rp70_m3dev_table_layout *out)
{
	size_t relay_bytes;
	size_t register_bytes;
	size_t limit;

	if (!out)
		return -EINVAL;
	if ((relay_bits & (F3RP70_M3DEV_RELAY_UNIT - 1U)) ||
	    (register_words & (F3RP70_M3DEV_REGISTER_UNIT - 1U)))
		return -F3RP70_M3DEV_ERR_INVALID_NUMBER;

	if (location == F3RP70_M3DEV_LOC_SHARED)
		return -F3RP70_M3DEV_ERR_NO_DEVICE;
	if (location != F3RP70_M3DEV_LOC_RAM &&
	    location != F3RP70_M3DEV_LOC_SRAM)
		return -F3RP70_M3DEV_ERR_INVALID_NUMBER;

	limit = location == F3RP70_M3DEV_LOC_SRAM ?
		F3RP70_M3DEV_SRAM_LIMIT : F3RP70_M3DEV_MAX_RAM_BYTES;
	relay_bytes = (size_t)(relay_bits >> F3RP70_M3DEV_BYTE_SHIFT);
	if (register_words > limit / sizeof(u16))
		return -ENOMEM;
	register_bytes = (size_t)register_words * sizeof(u16);
	if (relay_bytes > limit || register_bytes > limit - relay_bytes)
		return -ENOMEM;

	out->location = location;
	out->relay_bits = relay_bits;
	out->register_words = register_words;
	out->relay_bytes = relay_bytes;
	out->register_bytes = register_bytes;
	return 0;
}

static int f3rp70_m3dev_table_check_bits(const struct f3rp70_m3dev_table_layout *layout,
					 s32 no, u32 bit_count, u32 *start_bit)
{
	u32 start;

	if (!layout || !start_bit)
		return -EINVAL;
	if (no <= 0 || !bit_count || bit_count > layout->relay_bits)
		return -F3RP70_M3DEV_ERR_INVALID_NUMBER;
	start = (u32)(no - 1);
	if (start > layout->relay_bits - bit_count)
		return -F3RP70_M3DEV_ERR_INVALID_NUMBER;
	*start_bit = start;
	return 0;
}

static int f3rp70_m3dev_table_read_bits(const struct f3rp70_m3dev_table_io *io,
					u32 start_bit, u32 bit_count,
					u16 *words_out, u8 *bytes_out)
{
	u8 chunk[F3RP70_M3DEV_CHUNK_BYTES];
	u32 done = 0;

	if (!io || !io->read_relay)
		return -EINVAL;

	while (done < bit_count) {
		u32 cur_bit = start_bit + done;
		size_t first_byte = cur_bit >> F3RP70_M3DEV_BYTE_SHIFT;
		u32 bit_in_first = cur_bit & F3RP70_M3DEV_BYTE_MASK;
		u32 max_bits = F3RP70_M3DEV_CHUNK_BYTES *
			       F3RP70_M3DEV_BYTE_BITS - bit_in_first;
		u32 step = bit_count - done;
		size_t byte_len;
		u32 i;
		int ret;

		if (step > max_bits)
			step = max_bits;
		byte_len = ((size_t)bit_in_first + step +
			    F3RP70_M3DEV_BYTE_MASK) >>
			   F3RP70_M3DEV_BYTE_SHIFT;
		ret = io->read_relay(io->context, first_byte, chunk, byte_len);
		if (ret)
			return ret;

		for (i = 0; i < step; i++) {
			u32 pos = bit_in_first + i;
			u8 bit = (chunk[pos >> F3RP70_M3DEV_BYTE_SHIFT] >>
				  (pos & F3RP70_M3DEV_BYTE_MASK)) & 1U;
			u32 idx = done + i;

			if (words_out) {
				if (bit)
					words_out[idx >> F3RP70_M3DEV_WORD_SHIFT] |=
						(u16)(1U << (idx & F3RP70_M3DEV_WORD_BIT_MASK));
			} else {
				bytes_out[idx] = bit;
			}
		}
		done += step;
	}
	return 0;
}

static int f3rp70_m3dev_table_write_bits(const struct f3rp70_m3dev_table_io *io,
					 u32 start_bit, u32 bit_count,
					 const u16 *words_in,
					 const u8 *bytes_in)
{
	u8 chunk[F3RP70_M3DEV_CHUNK_BYTES];
	u32 done = 0;

	if (!io || !io->read_relay || !io->write_relay)
		return -EINVAL;

	while (done < bit_count) {
		u32 cur_bit = start_bit + done;
		size_t first_byte = cur_bit >> F3RP70_M3DEV_BYTE_SHIFT;
		u32 bit_in_first = cur_bit & F3RP70_M3DEV_BYTE_MASK;
		u32 max_bits = F3RP70_M3DEV_CHUNK_BYTES *
			       F3RP70_M3DEV_BYTE_BITS - bit_in_first;
		u32 step = bit_count - done;
		size_t byte_len;
		u32 i;
		int ret;

		if (step > max_bits)
			step = max_bits;
		byte_len = ((size_t)bit_in_first + step +
			    F3RP70_M3DEV_BYTE_MASK) >>
			   F3RP70_M3DEV_BYTE_SHIFT;
		/* Read-modify-write only when first or last byte is partial. */
		if (bit_in_first ||
		    ((bit_in_first + step) & F3RP70_M3DEV_BYTE_MASK)) {
			ret = io->read_relay(io->context, first_byte, chunk,
					     byte_len);
			if (ret)
				return ret;
		} else {
			memset(chunk, 0, byte_len);
		}

		for (i = 0; i < step; i++) {
			u32 pos = bit_in_first + i;
			u32 idx = done + i;
			u8 bit;

			if (words_in)
				bit = (words_in[idx >> F3RP70_M3DEV_WORD_SHIFT] >>
				       (idx & F3RP70_M3DEV_WORD_BIT_MASK)) & 1U;
			else
				bit = bytes_in[idx] ? 1U : 0U;

			if (bit)
				chunk[pos >> F3RP70_M3DEV_BYTE_SHIFT] |=
					(u8)(1U << (pos & F3RP70_M3DEV_BYTE_MASK));
			else
				chunk[pos >> F3RP70_M3DEV_BYTE_SHIFT] &=
					(u8)~(1U << (pos & F3RP70_M3DEV_BYTE_MASK));
		}

		ret = io->write_relay(io->context, first_byte, chunk, byte_len);
		if (ret)
			return ret;
		done += step;
	}
	return 0;
}

int f3rp70_m3dev_table_read_relay(const struct f3rp70_m3dev_table_layout *layout,
				  const struct f3rp70_m3dev_table_io *io,
				  s32 no, s32 num, u16 *out)
{
	u32 start_bit = 0;
	u32 bit_count;
	int ret;

	if (!out)
		return -EINVAL;
	if (num <= 0 || (u32)num > (~0U >> F3RP70_M3DEV_WORD_SHIFT))
		return -F3RP70_M3DEV_ERR_INVALID_NUMBER;
	bit_count = (u32)num << F3RP70_M3DEV_WORD_SHIFT;
	ret = f3rp70_m3dev_table_check_bits(layout, no, bit_count, &start_bit);
	if (ret)
		return ret;
	memset(out, 0, (size_t)num * sizeof(*out));
	return f3rp70_m3dev_table_read_bits(io, start_bit, bit_count, out, NULL);
}

int f3rp70_m3dev_table_write_relay(const struct f3rp70_m3dev_table_layout *layout,
				   const struct f3rp70_m3dev_table_io *io,
				   s32 no, s32 num, const u16 *in)
{
	u32 start_bit = 0;
	u32 bit_count;
	int ret;

	if (!in)
		return -EINVAL;
	if (num <= 0 || (u32)num > (~0U >> F3RP70_M3DEV_WORD_SHIFT))
		return -F3RP70_M3DEV_ERR_INVALID_NUMBER;
	bit_count = (u32)num << F3RP70_M3DEV_WORD_SHIFT;
	ret = f3rp70_m3dev_table_check_bits(layout, no, bit_count, &start_bit);
	if (ret)
		return ret;
	return f3rp70_m3dev_table_write_bits(io, start_bit, bit_count, in, NULL);
}

int f3rp70_m3dev_table_read_relay_b(const struct f3rp70_m3dev_table_layout *layout,
				    const struct f3rp70_m3dev_table_io *io,
				    s32 no, s32 num, u8 *out)
{
	u32 start_bit = 0;
	int ret;

	if (!out)
		return -EINVAL;
	if (num <= 0)
		return -F3RP70_M3DEV_ERR_INVALID_NUMBER;
	ret = f3rp70_m3dev_table_check_bits(layout, no, (u32)num, &start_bit);
	if (ret)
		return ret;
	return f3rp70_m3dev_table_read_bits(io, start_bit, (u32)num, NULL, out);
}

int f3rp70_m3dev_table_write_relay_b(const struct f3rp70_m3dev_table_layout *layout,
				     const struct f3rp70_m3dev_table_io *io,
				     s32 no, s32 num, const u8 *in)
{
	u32 start_bit = 0;
	int ret;

	if (!in)
		return -EINVAL;
	if (num <= 0)
		return -F3RP70_M3DEV_ERR_INVALID_NUMBER;
	ret = f3rp70_m3dev_table_check_bits(layout, no, (u32)num, &start_bit);
	if (ret)
		return ret;
	return f3rp70_m3dev_table_write_bits(io, start_bit, (u32)num, NULL, in);
}

static int f3rp70_m3dev_table_check_reg(const struct f3rp70_m3dev_table_layout *layout,
					s32 no, s32 num, size_t *offset,
					size_t *length)
{
	u32 start;

	if (!layout || !offset || !length)
		return -EINVAL;
	if (no <= 0 || num <= 0 || (u32)num > layout->register_words)
		return -F3RP70_M3DEV_ERR_INVALID_NUMBER;
	start = (u32)(no - 1);
	if (start > layout->register_words - (u32)num)
		return -F3RP70_M3DEV_ERR_INVALID_NUMBER;
	*offset = (size_t)start * sizeof(u16);
	*length = (size_t)num * sizeof(u16);
	return 0;
}

int f3rp70_m3dev_table_read_reg(const struct f3rp70_m3dev_table_layout *layout,
				const struct f3rp70_m3dev_table_io *io,
				s32 no, s32 num, u16 *out)
{
	u8 chunk[F3RP70_M3DEV_CHUNK_BYTES];
	size_t offset = 0;
	size_t remaining = 0;
	size_t word_index = 0;
	int ret;

	if (!io || !io->read_reg || !out)
		return -EINVAL;
	ret = f3rp70_m3dev_table_check_reg(layout, no, num, &offset, &remaining);
	if (ret)
		return ret;

	while (remaining) {
		size_t step = remaining < sizeof(chunk) ? remaining : sizeof(chunk);
		size_t i;

		ret = io->read_reg(io->context, offset, chunk, step);
		if (ret)
			return ret;
		for (i = 0; i < step; i += sizeof(u16)) {
			out[word_index++] = (u16)chunk[i] |
					    ((u16)chunk[i + 1] << 8);
		}
		offset += step;
		remaining -= step;
	}
	return 0;
}

int f3rp70_m3dev_table_write_reg(const struct f3rp70_m3dev_table_layout *layout,
				 const struct f3rp70_m3dev_table_io *io,
				 s32 no, s32 num, const u16 *in)
{
	u8 chunk[F3RP70_M3DEV_CHUNK_BYTES];
	size_t offset = 0;
	size_t remaining = 0;
	size_t word_index = 0;
	int ret;

	if (!io || !io->write_reg || !in)
		return -EINVAL;
	ret = f3rp70_m3dev_table_check_reg(layout, no, num, &offset, &remaining);
	if (ret)
		return ret;

	while (remaining) {
		size_t step = remaining < sizeof(chunk) ? remaining : sizeof(chunk);
		size_t i;

		for (i = 0; i < step; i += sizeof(u16)) {
			u16 word = in[word_index++];

			chunk[i] = (u8)(word & 0xffU);
			chunk[i + 1] = (u8)(word >> 8);
		}
		ret = io->write_reg(io->context, offset, chunk, step);
		if (ret)
			return ret;
		offset += step;
		remaining -= step;
	}
	return 0;
}
