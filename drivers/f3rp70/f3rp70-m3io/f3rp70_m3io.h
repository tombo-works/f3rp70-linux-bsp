/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (C) 2014-2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

#ifndef F3RP70_M3IO_H
#define F3RP70_M3IO_H

#ifdef __KERNEL__
#include <linux/types.h>
#else
#include <stdint.h>
#ifndef F3RP70_HOST_TYPES_DEFINED
#define F3RP70_HOST_TYPES_DEFINED
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int32_t s32;
typedef int64_t s64;
#endif
#endif

#include "f3rp70_m3io_uapi.h"

/* Opaque handle for the active f3rp70-m3io instance. */
struct f3rp70_m3io;

/*
 * Acquire a counted reference to the currently registered f3rp70-m3io
 * instance. Intended for Level 3 upper communication servers (such as
 * f3rp70-m3mcom). Returns 0 on success, -EINVAL for NULL output, or -ENODEV
 * if f3rp70-m3io is not currently registered.
 */
int f3rp70_m3io_get_active(struct f3rp70_m3io **io);
void f3rp70_m3io_put(struct f3rp70_m3io *io);

/*
 * Slot-level X/Y relay word access APIs.
 * unit is 0..7, slot is 1..16, first_word is 1-based.
 * All accessors automatically prepare the target module on first access.
 *
 * Returns 0 on success, -EINVAL for NULL handle/buffer, -ENODEV if the
 * handle has been unpublished, or the 4.14-compatible negative m3io error
 * code (-257..-262) / f3rp70-bus error.
 */
int f3rp70_m3io_read_input_words(struct f3rp70_m3io *io,
				 unsigned int unit, unsigned int slot,
				 unsigned int first_word, unsigned int words,
				 u16 *out);
int f3rp70_m3io_read_output_words(struct f3rp70_m3io *io,
				  unsigned int unit, unsigned int slot,
				  unsigned int first_word, unsigned int words,
				  u16 *out);
int f3rp70_m3io_write_output_words(struct f3rp70_m3io *io,
				   unsigned int unit, unsigned int slot,
				   unsigned int first_word, unsigned int words,
				   const u16 *data, const u16 *mask);

/*
 * Slot-level numeric data register R/W APIs (width = 1, 2, or 4 bytes;
 * first is 1-based). Automatically prepares the target module if needed.
 */
int f3rp70_m3io_read_register(struct f3rp70_m3io *io,
			      unsigned int unit, unsigned int slot,
			      unsigned int width, unsigned int first,
			      unsigned int count, void *buf);
int f3rp70_m3io_write_register(struct f3rp70_m3io *io,
			       unsigned int unit, unsigned int slot,
			       unsigned int width, unsigned int first,
			       unsigned int count, const void *buf);

#endif
