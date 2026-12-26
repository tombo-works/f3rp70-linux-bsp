// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2014-2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

#include <linux/errno.h>
#include <linux/mm.h>
#include <linux/slab.h>
#include <linux/uaccess.h>

#include "f3rp70_m3io_internal.h"

/* Legacy 4.14 /dev/m3io reserves DMA channel 2 and exposes channels 0, 1, 3, 4. */
#define F3RP70_M3IO_DMA_RESERVED_CH	2U
#define F3RP70_M3IO_DMA_WAIT_MS		500U

static bool f3rp70_m3io_dma_channel_valid(unsigned long ch)
{
	return ch < F3RP70_BUS_DMA_CHANNELS && ch != F3RP70_M3IO_DMA_RESERVED_CH;
}

static bool f3rp70_m3io_dma_check_removing(struct f3rp70_m3io *io)
{
	bool removing;

	mutex_lock(&io->lock);
	removing = io->removing;
	mutex_unlock(&io->lock);
	return removing;
}

static int f3rp70_m3io_dma_map_resolve_err(int ret)
{
	if (ret == -ENODEV)
		return -F3RP70_M3IO_ERR_NO_MODULE;
	if (ret == -EOPNOTSUPP)
		return -F3RP70_M3IO_ERR_INVALID_MODULE;
	if (ret == -ERANGE || ret == -EINVAL)
		return -F3RP70_M3IO_ERR_BAD_PARAM;
	return ret;
}

static int f3rp70_m3io_dma_resolve_direct(struct f3rp70_m3io *io, u32 raw_io,
					  unsigned int width,
					  unsigned int count, u32 *io_addr_out)
{
	struct f3rp70_bus_module_info *mods;
	unsigned int unit;
	int ret = -ERANGE;

	if (!(raw_io & ~1U))
		return -F3RP70_M3IO_ERR_BAD_PARAM;

	mods = kcalloc(F3RP70_BUS_SLOTS, sizeof(*mods), GFP_KERNEL);
	if (!mods)
		return -ENOMEM;

	for (unit = 0; unit < F3RP70_BUS_UNITS; unit++) {
		mutex_lock(&io->lock);
		ret = io->removing ? -ENODEV :
		      f3rp70_bus_read_modules(io->bus, unit, 1,
					      F3RP70_BUS_SLOTS, mods);
		mutex_unlock(&io->lock);
		if (ret)
			goto out_free;

		ret = f3rp70_m3io_module_match_dma_addr(mods, F3RP70_BUS_SLOTS,
							raw_io, width, count,
							io_addr_out);
		if (!ret)
			goto out_free;
	}
	ret = -F3RP70_M3IO_ERR_BAD_PARAM;

out_free:
	kfree(mods);
	return ret;
}

static long f3rp70_m3io_dma_start_ioctl(struct f3rp70_m3io *io,
					unsigned int cmd, unsigned long arg)
{
	struct f3rp70_bus_module_info mod;
	struct f3rp70_bus_dma_req req = { 0 };
	struct m3io_dma_param param;
	unsigned int width, mem_aligned;
	bool is_read, is_word, burst = false;
	u32 io_addr = 0;
	int ret;

	if (copy_from_user(&param, (void __user *)arg, sizeof(param)))
		return -EFAULT;

	is_read = cmd == M3IO_READ_DMA_WORD || cmd == M3IO_READ_DMA_LONG;
	is_word = cmd == M3IO_READ_DMA_WORD || cmd == M3IO_WRITE_DMA_WORD;
	width = is_word ? F3RP70_BUS_WORD_BYTES : F3RP70_M3IO_DWORD_BYTES;

	if (param.unit || param.slot || param.offset) {
		if (param.unit >= F3RP70_BUS_UNITS)
			return -F3RP70_M3IO_ERR_BAD_UNIT;
		if (!param.slot || param.slot > F3RP70_BUS_SLOTS)
			return -F3RP70_M3IO_ERR_BAD_SLOT;

		mutex_lock(&io->lock);
		ret = io->removing ? -ENODEV :
		      f3rp70_bus_read_modules(io->bus, param.unit, param.slot,
					      1, &mod);
		mutex_unlock(&io->lock);
		if (ret)
			return ret;
		if (!mod.name)
			return -F3RP70_M3IO_ERR_NO_MODULE;

		if (param.ch < 0 ||
		    !f3rp70_m3io_dma_channel_valid((unsigned long)param.ch) ||
		    !param.count)
			return -F3RP70_M3IO_ERR_BAD_PARAM;

		ret = f3rp70_m3io_module_resolve_dma(&mod, param.offset, width,
						     param.count, is_word,
						     &io_addr, &burst);
		if (ret)
			return f3rp70_m3io_dma_map_resolve_err(ret);
	} else {
		if (param.ch < 0 ||
		    !f3rp70_m3io_dma_channel_valid((unsigned long)param.ch) ||
		    !param.count)
			return -F3RP70_M3IO_ERR_BAD_PARAM;

		ret = f3rp70_m3io_dma_resolve_direct(io, param.io, width,
						     param.count, &io_addr);
		if (ret)
			return ret;
	}

	/*
	 * Validate 4 KiB DPRAM bounds with the same 1-bit right-shift
	 * truncation as legacy 4.14 setM3Dmac() before touching hardware.
	 */
	if (param.mem >= F3RP70_BUS_DMA_BUF_SIZE)
		return -F3RP70_M3IO_ERR_BAD_PARAM;
	mem_aligned = param.mem & ~1U;
	if (param.count > (F3RP70_BUS_DMA_BUF_SIZE - mem_aligned) / width)
		return -F3RP70_M3IO_ERR_BAD_PARAM;

	if (f3rp70_m3io_dma_check_removing(io))
		return -ENODEV;

	req = (struct f3rp70_bus_dma_req) {
		.channel = (unsigned int)param.ch,
		.mem_offset = mem_aligned,
		.io_addr = io_addr,
		.count = param.count,
		.width = width,
		.is_read = is_read,
		.burst = burst,
	};

	/* Called outside io->lock; f3rp70-bus guards IODMAC via bus->dma_lock. */
	ret = f3rp70_bus_dma_start(io->bus, &req);
	if (ret == -EBUSY || ret == -EIO) {
		dev_warn_ratelimited(io->dev, "DMA ch%u start failed: %d\n",
				     req.channel, ret);
		return -F3RP70_M3IO_ERR_DMA_ERROR;
	}
	if (ret == -EINVAL)
		return -F3RP70_M3IO_ERR_BAD_PARAM;
	return ret;
}

static long f3rp70_m3io_dma_check_ioctl(struct f3rp70_m3io *io,
					unsigned long arg)
{
	int ret;

	/* Legacy 4.14 M3IO_CHECK_DMA passes the channel number by value. */
	if (!f3rp70_m3io_dma_channel_valid(arg))
		return -F3RP70_M3IO_ERR_BAD_PARAM;
	if (f3rp70_m3io_dma_check_removing(io))
		return -ENODEV;

	ret = f3rp70_bus_dma_wait(io->bus, (unsigned int)arg,
				  F3RP70_M3IO_DMA_WAIT_MS);
	if (ret == -ETIMEDOUT || ret == -EIO || ret == -EBUSY) {
		dev_warn_ratelimited(io->dev, "DMA ch%lu wait failed: %d\n",
				     arg, ret);
		return -F3RP70_M3IO_ERR_DMA_ERROR;
	}
	if (ret == -EINVAL)
		return -F3RP70_M3IO_ERR_BAD_PARAM;
	return ret;
}

static long f3rp70_m3io_dma_dpram_ioctl(struct f3rp70_m3io *io,
					unsigned long arg, bool is_write)
{
	struct m3io_mem_access mem;
	size_t bytes;
	void *kbuf;
	int ret;

	if (copy_from_user(&mem, (void __user *)arg, sizeof(mem)))
		return -EFAULT;
	if (!mem.buf_ptr || !mem.size ||
	    mem.offset >= F3RP70_BUS_DMA_BUF_SIZE ||
	    mem.size > (F3RP70_BUS_DMA_BUF_SIZE - mem.offset) /
		       F3RP70_BUS_WORD_BYTES)
		return -F3RP70_M3IO_ERR_BAD_PARAM;
	if (f3rp70_m3io_dma_check_removing(io))
		return -ENODEV;

	bytes = (size_t)mem.size * F3RP70_BUS_WORD_BYTES;
	kbuf = kvmalloc(bytes, GFP_KERNEL);
	if (!kbuf)
		return -ENOMEM;

	if (is_write) {
		if (copy_from_user(kbuf, u64_to_user_ptr((u64)mem.buf_ptr),
				   bytes)) {
			ret = -EFAULT;
			goto out_free;
		}
		ret = f3rp70_bus_dma_buf_write(io->bus, mem.offset, kbuf,
					       bytes);
	} else {
		ret = f3rp70_bus_dma_buf_read(io->bus, mem.offset, kbuf, bytes);
		if (!ret && copy_to_user(u64_to_user_ptr((u64)mem.buf_ptr),
					 kbuf, bytes))
			ret = -EFAULT;
	}
	if (ret == -EINVAL)
		ret = -F3RP70_M3IO_ERR_BAD_PARAM;

out_free:
	kvfree(kbuf);
	return ret;
}

bool __f3rp70_m3io_dma_is_cmd(unsigned int cmd)
{
	return cmd == M3IO_READ_DMA_WORD || cmd == M3IO_WRITE_DMA_WORD ||
	       cmd == M3IO_READ_DMA_LONG || cmd == M3IO_WRITE_DMA_LONG ||
	       cmd == M3IO_CHECK_DMA || cmd == M3IO_READ_DPRAM_AREA ||
	       cmd == M3IO_WRITE_DPRAM_AREA;
}

long __f3rp70_m3io_dma_ioctl(struct f3rp70_m3io *io, unsigned int cmd,
			     unsigned long arg)
{
	if (cmd == M3IO_CHECK_DMA)
		return f3rp70_m3io_dma_check_ioctl(io, arg);
	if (cmd == M3IO_READ_DPRAM_AREA || cmd == M3IO_WRITE_DPRAM_AREA)
		return f3rp70_m3io_dma_dpram_ioctl(io, arg,
						   cmd == M3IO_WRITE_DPRAM_AREA);
	return f3rp70_m3io_dma_start_ioctl(io, cmd, arg);
}
