/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 Tombo Works */

#ifndef F3RP70_BUS_IRQ_TABLE_H
#define F3RP70_BUS_IRQ_TABLE_H

#include "f3rp70_bus_access.h"

/*
 * Pure logic for managing the legacy F3IPB_T interrupt polling table.
 * Initializes the table (clearing any stale warm-boot entries), projects I/O
 * and CPU notification state, and clears the table on shutdown.
 */
int f3rp70_bus_irq_table_init(const struct f3rp70_bus_mmio_ops *ops,
			      unsigned int self_slot);
int f3rp70_bus_irq_table_write_io(const struct f3rp70_bus_mmio_ops *ops,
				  unsigned int unit, unsigned int slot,
				  const struct f3rp70_bus_io_irq_state *state);
int f3rp70_bus_irq_table_write_cpu(const struct f3rp70_bus_mmio_ops *ops,
				   unsigned int slot, int qid);
void f3rp70_bus_irq_table_clear(const struct f3rp70_bus_mmio_ops *ops);

#endif
