// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2014-2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

#include <linux/delay.h>
#include <linux/errno.h>
#include <linux/ktime.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <asm/processor.h>

#include "f3rp70_bus_internal.h"

#define F3RP70_BUS_DMA_DEFAULT_TIMEOUT_MS	500U
#define F3RP70_BUS_DMA_MAX_TIMEOUT_MS		5000U
#define F3RP70_BUS_DMA_FAST_POLLS		64U
#define F3RP70_BUS_DMA_SLEEP_MIN_US		50U
#define F3RP70_BUS_DMA_SLEEP_MAX_US		100U
/* Legacy 4.14 BurstIow() retries once on a transient IODMAC bus error (-EIO). */
#define F3RP70_BUS_DMA_FLC_MAX_ATTEMPTS		2U

int f3rp70_bus_dma_start(struct f3rp70_bus *bus,
			 const struct f3rp70_bus_dma_req *req)
{
	int ret;

	if (!bus || !req)
		return -EINVAL;
	ret = __f3rp70_bus_dma_lock_live(bus);
	if (ret)
		return ret;
	ret = f3rp70_bus_dma_ctrl_start(&bus->ops, req);
	mutex_unlock(&bus->dma_lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_bus_dma_start);

/*
 * Bounded wait for IODMAC completion. Releases bus->dma_lock between polls so
 * concurrent DMA buffer accesses or other channels are not starved, and never
 * acquires bus->lock so RT I/O interrupts are unaffected.
 */
int f3rp70_bus_dma_wait(struct f3rp70_bus *bus, unsigned int channel,
			unsigned int timeout_ms)
{
	unsigned int polls = 0;
	ktime_t deadline;
	int ret;

	if (!bus || channel >= F3RP70_BUS_DMA_CHANNELS)
		return -EINVAL;

	if (!timeout_ms)
		timeout_ms = F3RP70_BUS_DMA_DEFAULT_TIMEOUT_MS;
	else if (timeout_ms > F3RP70_BUS_DMA_MAX_TIMEOUT_MS)
		timeout_ms = F3RP70_BUS_DMA_MAX_TIMEOUT_MS;

	deadline = ktime_add_ms(ktime_get(), timeout_ms);
	for (;;) {
		ret = __f3rp70_bus_dma_lock_live(bus);
		if (ret)
			return ret;
		ret = f3rp70_bus_dma_ctrl_poll(&bus->ops, channel);
		mutex_unlock(&bus->dma_lock);
		if (ret != -EAGAIN)
			return ret;

		if (ktime_after(ktime_get(), deadline)) {
			/* Re-check once after deadline to avoid RT preemption false timeout. */
			ret = __f3rp70_bus_dma_lock_live(bus);
			if (ret)
				return ret;
			ret = f3rp70_bus_dma_ctrl_poll(&bus->ops, channel);
			if (ret == -EAGAIN) {
				f3rp70_bus_dma_ctrl_clear(&bus->ops, channel);
				ret = -ETIMEDOUT;
			}
			mutex_unlock(&bus->dma_lock);
			return ret;
		}

		if (polls < F3RP70_BUS_DMA_FAST_POLLS) {
			polls++;
			cpu_relax();
		} else {
			usleep_range(F3RP70_BUS_DMA_SLEEP_MIN_US,
				     F3RP70_BUS_DMA_SLEEP_MAX_US);
		}
	}
}
EXPORT_SYMBOL_GPL(f3rp70_bus_dma_wait);

int f3rp70_bus_dma_buf_read(struct f3rp70_bus *bus, unsigned int offset,
			    void *data, size_t bytes)
{
	int ret;

	if (!bus || !data)
		return -EINVAL;
	ret = __f3rp70_bus_dma_lock_live(bus);
	if (ret)
		return ret;
	ret = f3rp70_bus_dma_ctrl_buf_read(&bus->ops, offset, data, bytes);
	mutex_unlock(&bus->dma_lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_bus_dma_buf_read);

int f3rp70_bus_dma_buf_write(struct f3rp70_bus *bus, unsigned int offset,
			     const void *data, size_t bytes)
{
	int ret;

	if (!bus || !data)
		return -EINVAL;
	ret = __f3rp70_bus_dma_lock_live(bus);
	if (ret)
		return ret;
	ret = f3rp70_bus_dma_ctrl_buf_write(&bus->ops, offset, data, bytes);
	mutex_unlock(&bus->dma_lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_bus_dma_buf_write);

/*
 * Synchronous 16-bit burst transfer between the FL-net FLC DPRAM region
 * (0x40150000, DMAC offset 0x10000) and a caller-validated I/O bus address on
 * DMAC channel 3, matching legacy 4.14 BurstIow() retry-once behavior without
 * spinning under a spinlock.
 */
int f3rp70_bus_dma_flc_burst(struct f3rp70_bus *bus, unsigned int flc_offset,
			     u32 io_addr, unsigned int words, bool is_read,
			     unsigned int timeout_ms)
{
	unsigned int attempt;
	int ret;

	if (!bus)
		return -EINVAL;

	for (attempt = 0; attempt < F3RP70_BUS_DMA_FLC_MAX_ATTEMPTS; attempt++) {
		ret = __f3rp70_bus_dma_lock_live(bus);
		if (ret)
			return ret;
		ret = f3rp70_bus_dma_ctrl_start_flc(&bus->ops, flc_offset,
						    io_addr, words, is_read);
		mutex_unlock(&bus->dma_lock);
		if (ret)
			return ret;

		ret = f3rp70_bus_dma_wait(bus, F3RP70_BUS_DMA_FLC_CHANNEL,
					  timeout_ms);
		if (ret != -EIO)
			return ret;
	}
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_bus_dma_flc_burst);

int f3rp70_bus_dma_flc_read(struct f3rp70_bus *bus, unsigned int offset,
			    u16 *data, unsigned int words)
{
	int ret;

	if (!bus || !data)
		return -EINVAL;
	ret = __f3rp70_bus_dma_lock_live(bus);
	if (ret)
		return ret;
	ret = f3rp70_bus_dma_ctrl_flc_read(&bus->ops, offset, data, words);
	mutex_unlock(&bus->dma_lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_bus_dma_flc_read);

int f3rp70_bus_dma_flc_write(struct f3rp70_bus *bus, unsigned int offset,
			     const u16 *data, unsigned int words)
{
	int ret;

	if (!bus || !data)
		return -EINVAL;
	ret = __f3rp70_bus_dma_lock_live(bus);
	if (ret)
		return ret;
	ret = f3rp70_bus_dma_ctrl_flc_write(&bus->ops, offset, data, words);
	mutex_unlock(&bus->dma_lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_bus_dma_flc_write);

int f3rp70_bus_dma_flc_zero(struct f3rp70_bus *bus)
{
	int ret;

	if (!bus)
		return -EINVAL;
	ret = __f3rp70_bus_dma_lock_live(bus);
	if (ret)
		return ret;
	ret = f3rp70_bus_dma_ctrl_flc_zero(&bus->ops);
	mutex_unlock(&bus->dma_lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_bus_dma_flc_zero);
