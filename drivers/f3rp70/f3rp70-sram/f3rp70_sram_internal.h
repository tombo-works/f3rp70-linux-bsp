/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 Tombo Works */

#ifndef F3RP70_SRAM_INTERNAL_H
#define F3RP70_SRAM_INTERNAL_H

#include <linux/build_bug.h>
#include <linux/completion.h>
#include <linux/kref.h>
#include <linux/mtd/mtd.h>
#include <linux/mtd/partitions.h>
#include <linux/mutex.h>
#include <linux/platform_device.h>
#include <linux/refcount.h>

#include "f3rp70_sram.h"
#include "f3rp70_sram_log_ring.h"
#include "f3rp70_sram_user_area.h"

static_assert(F3RP70_SRAM_USER_SIZE == F3RP70_SRAM_USER_AREA_SIZE,
	      "public and pure-logic user SRAM size must match");
static_assert(F3RP70_SRAM_TOTAL_SIZE == F3RP70_SRAM_USER_AREA_TOTAL_SIZE,
	      "public and pure-logic total SRAM size must match");
static_assert(F3RP70_SRAM_RESTORE_SIZE ==
	      F3RP70_SRAM_TOTAL_SIZE - F3RP70_SRAM_LOG_AREA_SIZE,
	      "restore region must stop at the SRAM log boundary");

struct f3rp70_sram {
	struct device *dev;
	struct kref ref;
	/* Serializes live state, log ring access, and user MTD transactions. */
	struct mutex lock;
	bool live;
	void __iomem *sram_base;
	void __iomem *log_base;
	struct f3rp70_sram_log_io log_io;
	struct f3rp70_sram_user_area_io user_area_io;
	struct mtd_info mtd;
	refcount_t mtd_users;
	struct completion mtd_users_released;
	bool accepting_mtd;
	bool log_initialized;
};

int __f3rp70_sram_publish(struct f3rp70_sram *sram);
void __f3rp70_sram_unpublish(struct f3rp70_sram *sram);
void __f3rp70_sram_put_internal(struct f3rp70_sram *sram);
void __f3rp70_sram_log_init_io(struct f3rp70_sram *sram);
void __f3rp70_sram_mtd_init_io(struct f3rp70_sram *sram);
void __f3rp70_sram_mtd_init_info(struct f3rp70_sram *sram, struct platform_device *pdev);
int __f3rp70_sram_mtd_register(struct f3rp70_sram *sram,
			       const struct mtd_partition *partition);
int __f3rp70_sram_mtd_unregister(struct f3rp70_sram *sram);
void __f3rp70_sram_mtd_wait_release(struct f3rp70_sram *sram);

#endif
