/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (C) 2014-2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

#ifndef F3RP70_SRAM_H
#define F3RP70_SRAM_H

#ifdef __KERNEL__
#include <linux/types.h>
#else
#include <stddef.h>
#endif

struct device;
struct f3rp70_sram;

/*
 * Legacy 4.14 8 MiB battery-backed SRAM map:
 *   0x000000..0x77ffff (7.50 MiB): User SRAM exposed as /dev/mtd1 ("user sram")
 *   0x780000..0x7bffff (256 KiB):  Reserved internal/backup gap (preserved by
 *                                  M3IO_STORE_SRAM / M3IO_RESTORE_SRAM)
 *   0x7c0000..0x7fffff (256 KiB):  m3tbl_log circular log ring (/proc/m3log)
 */
#define F3RP70_SRAM_USER_SIZE		0x780000U
#define F3RP70_SRAM_TOTAL_SIZE		0x800000U

#define F3RP70_SRAM_LOG_AREA_SIZE	0x40000U
#define F3RP70_SRAM_RESTORE_SIZE \
	(F3RP70_SRAM_TOTAL_SIZE - F3RP70_SRAM_LOG_AREA_SIZE)
#define F3RP70_SRAM_LOG_METADATA_SIZE	0x40U
#define F3RP70_SRAM_LOG_DATA_SIZE \
	(F3RP70_SRAM_LOG_AREA_SIZE - F3RP70_SRAM_LOG_METADATA_SIZE)
#define F3RP70_SRAM_LOG_MESSAGE_SIZE	128U
/*
 * Worst-case expansion when rendering 0x02 <payload> 0x03 records into
 * newline-terminated text: even a degenerate 1-byte STX-only pattern emits 1
 * '\n' per input byte, so 2x data size comfortably bounds all valid outputs.
 */
#define F3RP70_SRAM_LOG_RENDER_CAPACITY	(F3RP70_SRAM_LOG_DATA_SIZE * 2U)

/* Sleepable operations. A handle survives unbind, then returns -ENODEV. */
int f3rp70_sram_get(struct device *supplier, struct f3rp70_sram **sram);
int f3rp70_sram_get_active(struct f3rp70_sram **sram);
void f3rp70_sram_put(struct f3rp70_sram *sram);

int f3rp70_sram_log_add(struct f3rp70_sram *sram,
			const char message[F3RP70_SRAM_LOG_MESSAGE_SIZE]);
int f3rp70_sram_log_clear(struct f3rp70_sram *sram);
int f3rp70_sram_log_read(struct f3rp70_sram *sram, char *buffer,
			 size_t capacity, size_t *written);
int f3rp70_sram_user_read(struct f3rp70_sram *sram, size_t offset,
			  void *buffer, size_t length);
int f3rp70_sram_user_write(struct f3rp70_sram *sram, size_t offset,
			   const void *buffer, size_t length);
int f3rp70_sram_read_all(struct f3rp70_sram *sram, size_t offset,
			 void *buffer, size_t length);
int f3rp70_sram_write_restore(struct f3rp70_sram *sram, size_t offset,
			      const void *buffer, size_t length);

#endif
