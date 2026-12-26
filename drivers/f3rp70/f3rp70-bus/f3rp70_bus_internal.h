/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 Tombo Works */

#ifndef F3RP70_BUS_INTERNAL_H
#define F3RP70_BUS_INTERNAL_H

#include <linux/atomic.h>
#include <linux/io.h>
#include <linux/kref.h>
#include <linux/ktime.h>
#include <linux/mutex.h>
#include <linux/notifier.h>
#include <linux/spinlock.h>

#include "f3rp70_bus.h"
#include "f3rp70_bus_access.h"
#include "f3rp70_bus_cpu_com.h"
#include "f3rp70_bus_dma_ctrl.h"
#include "f3rp70_bus_irq_table.h"
#include "f3rp70_bus_subunit.h"

struct platform_device;

/*
 * Lock order:
 *   f3rp70_bus_registry_lock -> bus->lock -> bus->wdt_lock
 *   f3rp70_bus_registry_lock -> bus->dma_lock
 *   bus->iot_notifier (called ONLY outside bus->lock) -> subscriber locks -> bus->lock
 * bus->dma_lock protects IODMAC registers (BIC +0x520..0x5bf) and the 4 KiB
 * DMA work buffer (0x4014e000), which do not overlap bus->lock registers, so
 * DMA waits never block RT I/O interrupts. bus->lock and bus->dma_lock never
 * nest. Public bus APIs are sleepable except the WDT helpers, which use a
 * raw_spinlock_t so timer/hardirq/PREEMPT_RT callbacks can safely kick or
 * stop the hardware watchdog without sleeping.
 */
struct f3rp70_bus {
	struct device *dev;
	struct kref ref;
	struct mutex lock; /* Live state, BIC transfers, IRQ table, and CPU/RAS. */
	struct mutex dma_lock; /* Live DMA state, IODMAC regs, and DMA buffer. */
	raw_spinlock_t wdt_lock; /* Atomic/PREEMPT_RT-safe guard for BIC WDT. */
	bool live;
	bool dma_live;
	bool dma_ch3_flc_busy;
	bool dma_ch3_io_busy;
	ktime_t dma_ch3_io_deadline;
	bool wdt_live;
	bool pl_icr_ready;
	atomic_t iot_gen;
	struct blocking_notifier_head iot_notifier;
	struct f3rp70_bus_subunit_maf_cache maf_cache;
	void __iomem *base[F3RP70_BUS_REG_COUNT];
	struct f3rp70_bus_mmio_ops ops;
	struct f3rp70_bus_system system;
	struct platform_device *io_child;
	struct platform_device *cpu_child;
	struct platform_device *ras_child;
	struct platform_device *wdt_child;
};

static inline int __f3rp70_bus_lock_live(struct f3rp70_bus *bus)
{
	mutex_lock(&bus->lock);
	if (!bus->live) {
		mutex_unlock(&bus->lock);
		return -ENODEV;
	}
	return 0;
}

static inline int __f3rp70_bus_dma_lock_live(struct f3rp70_bus *bus)
{
	mutex_lock(&bus->dma_lock);
	if (!bus->dma_live) {
		mutex_unlock(&bus->dma_lock);
		return -ENODEV;
	}
	return 0;
}

int __f3rp70_bus_publish(struct f3rp70_bus *bus);
void __f3rp70_bus_unpublish(struct f3rp70_bus *bus);
void __f3rp70_bus_put_internal(struct f3rp70_bus *bus);

#endif
