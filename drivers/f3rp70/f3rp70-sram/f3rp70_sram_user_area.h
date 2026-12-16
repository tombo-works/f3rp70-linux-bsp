/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 Tombo Works */

#ifndef F3RP70_SRAM_USER_AREA_H
#define F3RP70_SRAM_USER_AREA_H

#ifdef __KERNEL__
#include <linux/types.h>
#else
#include <stddef.h>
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

#define F3RP70_SRAM_USER_AREA_SIZE		0x780000U
#define F3RP70_SRAM_USER_AREA_OFFSET		0x000000U
#define F3RP70_SRAM_USER_AREA_TOTAL_SIZE	0x800000U

struct f3rp70_sram_user_area_io {
	void *context;
	int (*read)(void *context, u64 offset, size_t length, u8 *buffer);
	int (*write)(void *context, u64 offset, size_t length, const u8 *buffer);
	int (*erase)(void *context, u64 offset, size_t length);
};

int f3rp70_sram_user_area_partition_offset(s64 master_offset, size_t length,
					   s64 *user_offset);
int f3rp70_sram_user_area_read(const struct f3rp70_sram_user_area_io *io,
			       s64 offset, size_t length, size_t *retlen,
			       u8 *buffer);
int f3rp70_sram_user_area_write(const struct f3rp70_sram_user_area_io *io,
				s64 offset, size_t length, size_t *retlen,
				const u8 *buffer);
int f3rp70_sram_user_area_erase(const struct f3rp70_sram_user_area_io *io,
				s64 offset, size_t length);

#endif
