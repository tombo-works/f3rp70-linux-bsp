/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 Tombo Works */

#ifndef F3RP70_BUS_DMA_CTRL_H
#define F3RP70_BUS_DMA_CTRL_H

#include "f3rp70_bus_access.h"

int f3rp70_bus_dma_ctrl_start(const struct f3rp70_bus_mmio_ops *ops,
			      const struct f3rp70_bus_dma_req *req);
int f3rp70_bus_dma_ctrl_start_flc(const struct f3rp70_bus_mmio_ops *ops,
				  unsigned int flc_offset, u32 io_addr,
				  unsigned int words, bool is_read);
int f3rp70_bus_dma_ctrl_poll(const struct f3rp70_bus_mmio_ops *ops,
			     unsigned int channel);
void f3rp70_bus_dma_ctrl_clear(const struct f3rp70_bus_mmio_ops *ops,
			       unsigned int channel);
int f3rp70_bus_dma_ctrl_buf_read(const struct f3rp70_bus_mmio_ops *ops,
				 unsigned int offset, void *data, size_t bytes);
int f3rp70_bus_dma_ctrl_buf_write(const struct f3rp70_bus_mmio_ops *ops,
				  unsigned int offset, const void *data,
				  size_t bytes);
int f3rp70_bus_dma_ctrl_flc_read(const struct f3rp70_bus_mmio_ops *ops,
				 unsigned int offset, u16 *data,
				 unsigned int words);
int f3rp70_bus_dma_ctrl_flc_write(const struct f3rp70_bus_mmio_ops *ops,
				  unsigned int offset, const u16 *data,
				  unsigned int words);
int f3rp70_bus_dma_ctrl_flc_zero(const struct f3rp70_bus_mmio_ops *ops);

#endif
