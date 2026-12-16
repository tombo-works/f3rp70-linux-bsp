/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 Tombo Works */

#ifndef F3RP70_SYSHW_INTERNAL_H
#define F3RP70_SYSHW_INTERNAL_H

#include <linux/io.h>
#include <linux/kref.h>
#include <linux/mutex.h>

#include "f3rp70_syshw.h"

struct platform_device;
struct gpio_desc;

#define F3RP70_SYSHW_LED_REGION_SIZE 0x10U
#define F3RP70_SYSHW_BIC_REGION_SIZE 0x04U
#define F3RP70_SYSHW_BRM_REGION_SIZE (F3RP70_SYSHW_BRM_WORDS * sizeof(u32))
#define F3RP70_SYSHW_MODE_BITS       4U

struct f3rp70_syshw {
	struct device *dev;
	struct platform_device *m3sysctl;
	struct kref ref;
	struct mutex lock; /* Live state and all register/GPIO transactions. */
	bool live;
	void __iomem *reg_led;
	void __iomem *reg_bic;
	void __iomem *reg_brm;
	u64 brm_phys_base;
	struct gpio_desc *rotsw[F3RP70_SYSHW_MODE_BITS];
};

void __f3rp70_syshw_init_hw(struct f3rp70_syshw *syshw);
void __f3rp70_syshw_put_internal(struct f3rp70_syshw *syshw);
int __f3rp70_syshw_publish(struct f3rp70_syshw *syshw);
void __f3rp70_syshw_unpublish(struct f3rp70_syshw *syshw);

#endif
