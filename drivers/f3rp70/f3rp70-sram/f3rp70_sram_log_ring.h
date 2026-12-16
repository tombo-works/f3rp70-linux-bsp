/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 Tombo Works */

#ifndef F3RP70_SRAM_LOG_RING_H
#define F3RP70_SRAM_LOG_RING_H

#include "f3rp70_sram.h"

#ifdef __KERNEL__
#include <linux/types.h>
#else
#include <stdbool.h>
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

#define F3RP70_SRAM_LOG_TIMESTAMP_MAX	32U

struct f3rp70_sram_log_io {
	void *context;
	u8 (*read)(void *context, size_t offset);
	void (*write)(void *context, size_t offset, u8 value);
	void (*fill)(void *context, size_t offset, u8 value, size_t length);
};

int f3rp70_sram_log_ring_init(const struct f3rp70_sram_log_io *io);
int f3rp70_sram_log_ring_clear(const struct f3rp70_sram_log_io *io);
int f3rp70_sram_log_ring_add(const struct f3rp70_sram_log_io *io,
			     const char message[F3RP70_SRAM_LOG_MESSAGE_SIZE],
			     const char *timestamp, size_t timestamp_length);
int f3rp70_sram_log_ring_render(const u8 *snapshot, char *buffer, size_t capacity,
				size_t *written);

#endif
