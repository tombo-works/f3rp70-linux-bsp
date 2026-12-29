/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 Tombo Works */

#ifndef F3RP70_M3RAS_INTERNAL_H
#define F3RP70_M3RAS_INTERNAL_H

#include <linux/build_bug.h>
#include <linux/fs.h>
#include <linux/kref.h>
#include <linux/miscdevice.h>
#include <linux/mutex.h>

#include "f3rp70_bus.h"
#include "f3rp70_m3ras_lr.h"
#include "f3rp70_m3ras_uapi.h"
#include "f3rp70_sram.h"

static_assert(sizeof(struct m3ras_lr_status) == 20, "m3ras_lr_status ABI");
static_assert(sizeof(struct m3ras_cpu_status) == 8, "m3ras_cpu_status ABI");
static_assert(sizeof(struct m3ras_notify_fail) == 8, "m3ras_notify_fail ABI");
static_assert(F3RP70_M3RAS_LR_SLOTS == F3RP70_BUS_SLOTS, "LR slots match bus");
static_assert(F3RP70_M3RAS_LR_UNITS == F3RP70_BUS_UNITS, "LR units match bus");
static_assert(sizeof(((struct m3ras_lr_status *)0)->wire_ng_position) /
	      sizeof(((struct m3ras_lr_status *)0)->wire_ng_position[0]) ==
	      F3RP70_M3RAS_LR_UNITS, "LR wire_ng_position count");

#define F3RP70_M3RAS_FAIL_CONTROL	0x80U
#define F3RP70_M3RAS_FAIL_STATUS	0x01U
#define F3RP70_M3RAS_FAIL_MSG_POWER	0x0001U
#define F3RP70_M3RAS_FAIL_MSG_LINE	0x0002U
#define F3RP70_M3RAS_HEAT_BIT		0x00000002U
#define F3RP70_M3RAS_BATTERY_BIT	0x00008000U

struct f3rp70_m3ras {
	struct device *dev;
	struct f3rp70_bus *bus;
	struct f3rp70_sram *sram;
	struct kref ref;
	struct mutex lock; /* Serializes FD/IRQ operations and remove teardown. */
	struct f3rp70_m3ras_lr_state lr_state;
	struct miscdevice misc;
	int fail_irq;
	int alarm_irq;
	int fail_qid;
	int heat_qid;
	bool stopping;
	bool fail_irq_enabled;
	bool alarm_irq_enabled;
};

void __f3rp70_m3ras_driver_free(struct kref *ref);
extern const struct file_operations __f3rp70_m3ras_chrdev_fops;

int __f3rp70_m3ras_alarm_init(struct f3rp70_m3ras *ras);
int __f3rp70_m3ras_alarm_register_fail(struct f3rp70_m3ras *ras, int mode,
				       int qid);
int __f3rp70_m3ras_alarm_register_heat(struct f3rp70_m3ras *ras, int qid);
int __f3rp70_m3ras_alarm_enable_monitors(struct f3rp70_m3ras *ras);
/*
 * Return 1 when the alarm interrupt was handled, 0 for IRQ_NONE, or a negative
 * errno when hardware masking failed and the caller must mask the IRQ line.
 */
int __f3rp70_m3ras_alarm_handle_fail(struct f3rp70_m3ras *ras);
int __f3rp70_m3ras_alarm_handle_pl(struct f3rp70_m3ras *ras);
void __f3rp70_m3ras_alarm_stop(struct f3rp70_m3ras *ras);

#endif
