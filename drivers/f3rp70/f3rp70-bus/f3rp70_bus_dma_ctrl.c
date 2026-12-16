// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2014-2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

#ifdef __KERNEL__
#include <linux/errno.h>
#include <linux/types.h>
#else
#include <errno.h>
#endif

#include "f3rp70_bus_dma_ctrl.h"

static unsigned int f3rp70_bus_dma_ctrl_chan_base(unsigned int channel)
{
	return F3RP70_BUS_BIC_DMAC_BASE + channel * F3RP70_BUS_BIC_DMAC_STRIDE;
}

static u8 f3rp70_bus_dma_ctrl_encode_mode(unsigned int width, bool is_read,
					  bool burst)
{
	u8 mode;

	if (width == 4U)
		return is_read ? F3RP70_BUS_DMAC_MOD_READ32 :
				 F3RP70_BUS_DMAC_MOD_WRITE32;

	mode = is_read ? F3RP70_BUS_DMAC_MOD_READ16 :
			 F3RP70_BUS_DMAC_MOD_WRITE16;
	if (burst)
		mode |= F3RP70_BUS_DMAC_MOD_BURST_BIT;
	return mode;
}

int f3rp70_bus_dma_ctrl_start(const struct f3rp70_bus_mmio_ops *ops,
			      const struct f3rp70_bus_dma_req *req)
{
	unsigned int base, mem_aligned;
	u32 io_aligned;
	u8 mode, status;

	if (!ops || !req || req->channel >= F3RP70_BUS_DMA_CHANNELS ||
	    !req->count || (req->width != 2U && req->width != 4U) ||
	    (req->burst && req->width != 2U))
		return -EINVAL;

	/*
	 * Legacy 4.14 setM3Dmac() shifts both DMA addresses right by 1 to form
	 * 16-bit word addresses, silently dropping bit 0. Genuine Yokogawa
	 * ert3dgsd relies on this truncation by passing odd I/O offsets
	 * (inRegOffsetAddr + 33 = 0x006d for F3HA12-1R). Align down to match
	 * 4.14 while strictly enforcing the 4 KiB on-chip DMA buffer bound.
	 */
	if (req->mem_offset >= F3RP70_BUS_DMA_BUF_SIZE)
		return -EINVAL;
	mem_aligned = req->mem_offset & ~1U;
	if (req->count > (F3RP70_BUS_DMA_BUF_SIZE - mem_aligned) / req->width)
		return -EINVAL;

	io_aligned = req->io_addr & ~1U;
	if (!io_aligned)
		return -EINVAL;

	base = f3rp70_bus_dma_ctrl_chan_base(req->channel);
	status = f3rp70_bus_access_bic_read8(ops, base + F3RP70_BUS_DMAC_STS);
	if (status & F3RP70_BUS_DMAC_STS_RUN)
		return -EBUSY;

	mode = f3rp70_bus_dma_ctrl_encode_mode(req->width, req->is_read,
					       req->burst);

	/* Program mode, addresses, count, then launch with RUN | STCL. */
	f3rp70_bus_access_bic_write8(ops, base + F3RP70_BUS_DMAC_MOD, mode);
	f3rp70_bus_access_bic_write32(ops, base + F3RP70_BUS_DMAC_ADR0,
				      f3rp70_bus_access_wordswap(((u32)mem_aligned +
								  F3RP70_BUS_DMA_BUF_DMAC_OFF) >>
								 1));
	f3rp70_bus_access_bic_write32(ops, base + F3RP70_BUS_DMAC_ADR1,
				      f3rp70_bus_access_wordswap(io_aligned >> 1));
	f3rp70_bus_access_bic_write32(ops, base + F3RP70_BUS_DMAC_CNT,
				      f3rp70_bus_access_wordswap(req->count));
	f3rp70_bus_access_bic_write8(ops, base + F3RP70_BUS_DMAC_CTL,
				     F3RP70_BUS_DMAC_CTL_RUN |
				     F3RP70_BUS_DMAC_CTL_STCL);
	return 0;
}

int f3rp70_bus_dma_ctrl_start_flc(const struct f3rp70_bus_mmio_ops *ops,
				  unsigned int flc_offset, u32 io_addr,
				  unsigned int words, bool is_read)
{
	unsigned int base;
	u8 mode, status;

	if (!ops || !words || (flc_offset & 1U) ||
	    flc_offset >= F3RP70_BUS_DMA_FLC_SIZE ||
	    words > (F3RP70_BUS_DMA_FLC_SIZE - flc_offset) / sizeof(u16) ||
	    !io_addr || (io_addr & 1U))
		return -EINVAL;

	base = f3rp70_bus_dma_ctrl_chan_base(F3RP70_BUS_DMA_FLC_CHANNEL);
	status = f3rp70_bus_access_bic_read8(ops, base + F3RP70_BUS_DMAC_STS);
	if (status & F3RP70_BUS_DMAC_STS_RUN)
		return -EBUSY;

	mode = f3rp70_bus_dma_ctrl_encode_mode(sizeof(u16), is_read, true);
	f3rp70_bus_access_bic_write8(ops, base + F3RP70_BUS_DMAC_MOD, mode);
	f3rp70_bus_access_bic_write32(ops, base + F3RP70_BUS_DMAC_ADR0,
				      f3rp70_bus_access_wordswap(((u32)flc_offset +
								  F3RP70_BUS_FLC_DMAC_OFF) >>
								 1));
	f3rp70_bus_access_bic_write32(ops, base + F3RP70_BUS_DMAC_ADR1,
				      f3rp70_bus_access_wordswap(io_addr >> 1));
	f3rp70_bus_access_bic_write32(ops, base + F3RP70_BUS_DMAC_CNT,
				      f3rp70_bus_access_wordswap(words));
	f3rp70_bus_access_bic_write8(ops, base + F3RP70_BUS_DMAC_CTL,
				     F3RP70_BUS_DMAC_CTL_RUN |
				     F3RP70_BUS_DMAC_CTL_STCL);
	return 0;
}

int f3rp70_bus_dma_ctrl_poll(const struct f3rp70_bus_mmio_ops *ops,
			     unsigned int channel)
{
	unsigned int base;
	u8 status, err;

	if (!ops || channel >= F3RP70_BUS_DMA_CHANNELS)
		return -EINVAL;

	base = f3rp70_bus_dma_ctrl_chan_base(channel);
	status = f3rp70_bus_access_bic_read8(ops, base + F3RP70_BUS_DMAC_STS);
	if (!status)
		return 0;
	if (status & F3RP70_BUS_DMAC_STS_ERR) {
		f3rp70_bus_dma_ctrl_clear(ops, channel);
		return -EIO;
	}
	if (!(status & F3RP70_BUS_DMAC_STS_END))
		return -EAGAIN;

	err = f3rp70_bus_access_bic_read8(ops, base + F3RP70_BUS_DMAC_ERR);
	if (err) {
		f3rp70_bus_dma_ctrl_clear(ops, channel);
		return -EIO;
	}
	return 0;
}

void f3rp70_bus_dma_ctrl_clear(const struct f3rp70_bus_mmio_ops *ops,
			       unsigned int channel)
{
	unsigned int base;

	if (!ops || channel >= F3RP70_BUS_DMA_CHANNELS)
		return;

	base = f3rp70_bus_dma_ctrl_chan_base(channel);
	f3rp70_bus_access_bic_write8(ops, base + F3RP70_BUS_DMAC_CTL,
				     F3RP70_BUS_DMAC_CTL_STCL);
}

int f3rp70_bus_dma_ctrl_buf_read(const struct f3rp70_bus_mmio_ops *ops,
				 unsigned int offset, void *data, size_t bytes)
{
	u8 *out = data;
	size_t pos = 0;

	if (!ops || !data || !bytes || offset >= F3RP70_BUS_DMA_BUF_SIZE ||
	    bytes > F3RP70_BUS_DMA_BUF_SIZE - offset)
		return -EINVAL;

	if ((offset + pos) & 1U) {
		out[pos] = ops->read8(ops->context, F3RP70_BUS_REG_DMA_BUF,
				      offset + pos);
		pos++;
	}
	while (bytes - pos >= sizeof(u16)) {
		u16 word = ops->read16(ops->context, F3RP70_BUS_REG_DMA_BUF,
				       offset + pos);

		out[pos] = (u8)(word & 0xffU);
		out[pos + 1] = (u8)(word >> 8);
		pos += sizeof(u16);
	}
	if (pos < bytes)
		out[pos] = ops->read8(ops->context, F3RP70_BUS_REG_DMA_BUF,
				      offset + pos);
	return 0;
}

int f3rp70_bus_dma_ctrl_buf_write(const struct f3rp70_bus_mmio_ops *ops,
				  unsigned int offset, const void *data,
				  size_t bytes)
{
	const u8 *in = data;
	size_t pos = 0;

	if (!ops || !data || !bytes || offset >= F3RP70_BUS_DMA_BUF_SIZE ||
	    bytes > F3RP70_BUS_DMA_BUF_SIZE - offset)
		return -EINVAL;

	if ((offset + pos) & 1U) {
		ops->write8(ops->context, F3RP70_BUS_REG_DMA_BUF,
			    offset + pos, in[pos]);
		pos++;
	}
	while (bytes - pos >= sizeof(u16)) {
		u16 word = (u16)in[pos] | ((u16)in[pos + 1] << 8);

		ops->write16(ops->context, F3RP70_BUS_REG_DMA_BUF,
			     offset + pos, word);
		pos += sizeof(u16);
	}
	if (pos < bytes)
		ops->write8(ops->context, F3RP70_BUS_REG_DMA_BUF,
			    offset + pos, in[pos]);
	return 0;
}

int f3rp70_bus_dma_ctrl_flc_read(const struct f3rp70_bus_mmio_ops *ops,
				 unsigned int offset, u16 *data,
				 unsigned int words)
{
	unsigned int i;

	if (!ops || !data || (offset & 1U) ||
	    offset > F3RP70_BUS_DMA_FLC_SIZE ||
	    words > (F3RP70_BUS_DMA_FLC_SIZE - offset) / sizeof(u16))
		return -EINVAL;

	for (i = 0; i < words; i++)
		data[i] = ops->read16(ops->context, F3RP70_BUS_REG_FLC_BUF,
				      offset + i * sizeof(u16));
	return 0;
}

int f3rp70_bus_dma_ctrl_flc_write(const struct f3rp70_bus_mmio_ops *ops,
				  unsigned int offset, const u16 *data,
				  unsigned int words)
{
	unsigned int i;

	if (!ops || !data || (offset & 1U) ||
	    offset > F3RP70_BUS_DMA_FLC_SIZE ||
	    words > (F3RP70_BUS_DMA_FLC_SIZE - offset) / sizeof(u16))
		return -EINVAL;

	for (i = 0; i < words; i++)
		ops->write16(ops->context, F3RP70_BUS_REG_FLC_BUF,
			     offset + i * sizeof(u16), data[i]);
	return 0;
}

int f3rp70_bus_dma_ctrl_flc_zero(const struct f3rp70_bus_mmio_ops *ops)
{
	unsigned int off;

	if (!ops)
		return -EINVAL;

	for (off = 0; off < F3RP70_BUS_DMA_FLC_SIZE; off += sizeof(u16))
		ops->write16(ops->context, F3RP70_BUS_REG_FLC_BUF, off, 0);
	return 0;
}
