/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 Tombo Works */

#ifndef F3RP70_BUS_CPU_COM_H
#define F3RP70_BUS_CPU_COM_H

#include "f3rp70_bus_access.h"

int f3rp70_bus_cpu_com_read8(const struct f3rp70_bus_mmio_ops *ops,
			     unsigned int offset, u8 *value);
int f3rp70_bus_cpu_com_read16(const struct f3rp70_bus_mmio_ops *ops,
			      unsigned int offset, u16 *value);
int f3rp70_bus_cpu_com_write8(const struct f3rp70_bus_mmio_ops *ops,
			      unsigned int offset, u8 value);
int f3rp70_bus_cpu_com_write16(const struct f3rp70_bus_mmio_ops *ops,
			       unsigned int offset, u16 value);
int f3rp70_bus_cpu_com_ack(const struct f3rp70_bus_mmio_ops *ops);
int f3rp70_bus_cpu_com_signal(const struct f3rp70_bus_mmio_ops *ops);
int f3rp70_bus_cpu_com_signal_slot(const struct f3rp70_bus_mmio_ops *ops,
				   unsigned int self_slot,
				   unsigned int target_slot);
int f3rp70_bus_cpu_com_remote_read16(const struct f3rp70_bus_mmio_ops *ops,
				     u32 cpuad, unsigned int offset,
				     u16 *buf, unsigned int words);
int f3rp70_bus_cpu_com_remote_write16(const struct f3rp70_bus_mmio_ops *ops,
				      u32 cpuad, unsigned int offset,
				      const u16 *buf, unsigned int words);
int f3rp70_bus_cpu_com_cra_read16(const struct f3rp70_bus_mmio_ops *ops,
				  unsigned int self_slot,
				  unsigned int target_slot, u32 cpuad,
				  unsigned int word_offset, u16 *buf,
				  unsigned int words);
int f3rp70_bus_cpu_com_cra_write16(const struct f3rp70_bus_mmio_ops *ops,
				   unsigned int self_slot,
				   unsigned int target_slot, u32 cpuad,
				   unsigned int word_offset,
				   const u16 *buf, unsigned int words);
int f3rp70_bus_cpu_com_cca_write_req(const struct f3rp70_bus_mmio_ops *ops,
				     unsigned int target_slot,
				     const u8 *buf, size_t len);
int f3rp70_bus_cpu_com_cca_read_res_size(const struct f3rp70_bus_mmio_ops *ops,
					 unsigned int target_slot,
					 u16 *data_size);
int f3rp70_bus_cpu_com_cca_read_res(const struct f3rp70_bus_mmio_ops *ops,
				    unsigned int target_slot,
				    u8 *buf, size_t len);
int f3rp70_bus_cpu_com_cca_set_flags(const struct f3rp70_bus_mmio_ops *ops,
				     unsigned int target_slot, u8 end_flag,
				     u8 res_flag, u8 req_flag);
int f3rp70_bus_cpu_com_cca_read_res_flag(const struct f3rp70_bus_mmio_ops *ops,
					 unsigned int target_slot,
					 u8 *res_flag);
int f3rp70_bus_cpu_com_cca_read_req_flag(const struct f3rp70_bus_mmio_ops *ops,
					 unsigned int target_slot,
					 u8 *req_flag);
int f3rp70_bus_cpu_com_cca_read_req(const struct f3rp70_bus_mmio_ops *ops,
				    unsigned int target_slot, size_t offset,
				    u8 *buf, size_t len);
int f3rp70_bus_cpu_com_cca_write_res(const struct f3rp70_bus_mmio_ops *ops,
				     unsigned int target_slot,
				     const u8 *buf, size_t len);
int f3rp70_bus_cpu_com_cca_complete_res(const struct f3rp70_bus_mmio_ops *ops,
					unsigned int target_slot);
int f3rp70_bus_cpu_com_read_factors(const struct f3rp70_bus_mmio_ops *ops,
				    u16 *err_factor, u16 *alm_factors);
int f3rp70_bus_cpu_com_set_progrun(const struct f3rp70_bus_mmio_ops *ops,
				   bool running);

#endif
