// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2014-2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

#include <linux/errno.h>
#include <linux/io.h>
#include <linux/module.h>
#include <linux/slab.h>
#include <linux/time.h>
#include <linux/timekeeping.h>

#include "f3rp70_sram_internal.h"

#define F3RP70_SRAM_LOG_SECS_PER_MIN	60
#define F3RP70_SRAM_LOG_TM_BASE_YEAR	1900

static u8 f3rp70_sram_log_read_io(void *context, size_t offset)
{
	struct f3rp70_sram *sram = context;

	return readb((u8 __iomem *)sram->log_base + offset);
}

static void f3rp70_sram_log_write_io(void *context, size_t offset, u8 value)
{
	struct f3rp70_sram *sram = context;

	writeb(value, (u8 __iomem *)sram->log_base + offset);
}

static void f3rp70_sram_log_fill_io(void *context, size_t offset, u8 value, size_t length)
{
	struct f3rp70_sram *sram = context;

	memset_io((u8 __iomem *)sram->log_base + offset, value, length);
}

void __f3rp70_sram_log_init_io(struct f3rp70_sram *sram)
{
	sram->log_io.context = sram;
	sram->log_io.read = f3rp70_sram_log_read_io;
	sram->log_io.write = f3rp70_sram_log_write_io;
	sram->log_io.fill = f3rp70_sram_log_fill_io;
}

/*
 * Defer ring initialization until the first log access so probe() never
 * overwrites battery-dead uninitialized SRAM with 0xff before diagnostics can
 * dump its raw contents.
 */
static int f3rp70_sram_log_ensure_initialized(struct f3rp70_sram *sram)
{
	int ret;

	if (sram->log_initialized)
		return 0;

	ret = f3rp70_sram_log_ring_init(&sram->log_io);
	if (!ret)
		sram->log_initialized = true;

	return ret;
}

int f3rp70_sram_log_add(struct f3rp70_sram *sram,
			const char message[F3RP70_SRAM_LOG_MESSAGE_SIZE])
{
	char timestamp[F3RP70_SRAM_LOG_TIMESTAMP_MAX];
	struct timespec64 now;
	struct tm tm;
	int timestamp_length;
	int ret;

	if (!sram || !message)
		return -EINVAL;

	mutex_lock(&sram->lock);
	if (!sram->live) {
		ret = -ENODEV;
		goto out;
	}

	ret = f3rp70_sram_log_ensure_initialized(sram);
	if (ret)
		goto out;

	ktime_get_real_ts64(&now);
	time64_to_tm(now.tv_sec,
		     -READ_ONCE(sys_tz.tz_minuteswest) * F3RP70_SRAM_LOG_SECS_PER_MIN,
		     &tm);
	timestamp_length = scnprintf(timestamp, sizeof(timestamp),
				     "%04ld/%02d/%02d %02d:%02d:%02d# ",
				     tm.tm_year + F3RP70_SRAM_LOG_TM_BASE_YEAR,
				     tm.tm_mon + 1, tm.tm_mday, tm.tm_hour,
				     tm.tm_min, tm.tm_sec);
	ret = f3rp70_sram_log_ring_add(&sram->log_io, message, timestamp,
				       timestamp_length);
out:
	mutex_unlock(&sram->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_sram_log_add);

int f3rp70_sram_log_clear(struct f3rp70_sram *sram)
{
	int ret;

	if (!sram)
		return -EINVAL;

	mutex_lock(&sram->lock);
	if (!sram->live) {
		ret = -ENODEV;
	} else {
		ret = f3rp70_sram_log_ring_clear(&sram->log_io);
		if (!ret)
			sram->log_initialized = true;
	}
	mutex_unlock(&sram->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_sram_log_clear);

int f3rp70_sram_log_read(struct f3rp70_sram *sram, char *buffer,
			 size_t capacity, size_t *written)
{
	u8 *snapshot;
	int ret;

	if (written)
		*written = 0;
	if (!sram || !buffer || !written)
		return -EINVAL;

	snapshot = kvmalloc(F3RP70_SRAM_LOG_AREA_SIZE, GFP_KERNEL);
	if (!snapshot)
		return -ENOMEM;

	mutex_lock(&sram->lock);
	if (!sram->live) {
		ret = -ENODEV;
	} else {
		ret = f3rp70_sram_log_ensure_initialized(sram);
		if (!ret)
			memcpy_fromio(snapshot, sram->log_base,
				      F3RP70_SRAM_LOG_AREA_SIZE);
	}
	mutex_unlock(&sram->lock);
	if (!ret)
		ret = f3rp70_sram_log_ring_render(snapshot, buffer, capacity, written);
	kvfree(snapshot);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_sram_log_read);
