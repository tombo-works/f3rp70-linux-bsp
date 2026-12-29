/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 Tombo Works */

#ifndef F3RP70_M3WDT_INTERNAL_H
#define F3RP70_M3WDT_INTERNAL_H

#include <linux/build_bug.h>
#include <linux/fs.h>
#include <linux/kref.h>
#include <linux/ktime.h>
#include <linux/miscdevice.h>
#include <linux/mutex.h>
#include <linux/pid.h>
#include <linux/spinlock.h>
#include <linux/timer.h>

#include "f3rp70_bus.h"
#include "f3rp70_m3wdt_state.h"
#include "f3rp70_m3wdt_uapi.h"

static_assert(_IOC_TYPE(M3WDT_SETTIMEOUT) == F3RP70_M3WDT_MAGIC &&
	      _IOC_NR(M3WDT_SETTIMEOUT) == 0, "M3WDT_SETTIMEOUT ABI");
static_assert(_IOC_TYPE(M3WDT_KEEPALIVE) == F3RP70_M3WDT_MAGIC &&
	      _IOC_NR(M3WDT_KEEPALIVE) == 1, "M3WDT_KEEPALIVE ABI");
static_assert(_IOC_TYPE(M3WDT_START) == F3RP70_M3WDT_MAGIC &&
	      _IOC_NR(M3WDT_START) == 2, "M3WDT_START ABI");
static_assert(_IOC_TYPE(M3WDT_STOP) == F3RP70_M3WDT_MAGIC &&
	      _IOC_NR(M3WDT_STOP) == 3, "M3WDT_STOP ABI");
static_assert(_IOC_TYPE(M3WDT_SETMODE) == F3RP70_M3WDT_MAGIC &&
	      _IOC_NR(M3WDT_SETMODE) == 4, "M3WDT_SETMODE ABI");
static_assert(_IOC_TYPE(M3WDT_GETMODE) == F3RP70_M3WDT_MAGIC &&
	      _IOC_NR(M3WDT_GETMODE) == 5 &&
	      _IOC_DIR(M3WDT_GETMODE) == _IOC_WRITE, "M3WDT_GETMODE ABI");

struct device;

struct f3rp70_m3wdt {
	struct device *dev;
	struct f3rp70_bus *bus;
	struct kref ref;
	/* Serializes sleepable open/release/ioctl/remove and timer sync. */
	struct mutex op_lock;
	/* Protects removing, state, and target PID across ioctl and timer. */
	spinlock_t lock;
	bool removing;
	struct miscdevice misc;
	struct timer_list timer;
	ktime_t last_ktime;
	struct f3rp70_m3wdt_state state;
	struct pid *pid;
};

extern const struct file_operations __f3rp70_m3wdt_chrdev_fops;

void __f3rp70_m3wdt_driver_free(struct kref *ref);
void __f3rp70_m3wdt_driver_stop_timer(struct f3rp70_m3wdt *wdt);
void __f3rp70_m3wdt_driver_arm_timer(struct f3rp70_m3wdt *wdt);

#endif
