// SPDX-License-Identifier: GPL-2.0-only
/* Copyright (C) 2026 Tombo Works */

#include <linux/errno.h>
#include <linux/export.h>
#include <linux/kref.h>
#include <linux/module.h>
#include <linux/mutex.h>

#include "f3rp70_m3cpu_internal.h"

/* Lock order: f3rp70_m3cpu_registry_lock -> cpu->lock -> bus->lock. */
static DEFINE_MUTEX(f3rp70_m3cpu_registry_lock);
static struct f3rp70_m3cpu *f3rp70_m3cpu_registered;

int __f3rp70_m3cpu_publish(struct f3rp70_m3cpu *cpu)
{
	int ret = 0;

	mutex_lock(&f3rp70_m3cpu_registry_lock);
	if (f3rp70_m3cpu_registered) {
		ret = -EBUSY;
	} else {
		mutex_lock(&cpu->lock);
		WRITE_ONCE(cpu->removing, false);
		mutex_unlock(&cpu->lock);
		f3rp70_m3cpu_registered = cpu;
	}
	mutex_unlock(&f3rp70_m3cpu_registry_lock);
	return ret;
}

void __f3rp70_m3cpu_unpublish(struct f3rp70_m3cpu *cpu)
{
	mutex_lock(&f3rp70_m3cpu_registry_lock);
	if (f3rp70_m3cpu_registered == cpu)
		f3rp70_m3cpu_registered = NULL;
	mutex_lock(&cpu->lock);
	/*
	 * Mask the level-high CPU IRQ and wake blocked command waiters in the
	 * same critical section as removing = true so the threaded ISR cannot
	 * return IRQ_NONE on an unmasked line during remove().
	 */
	WRITE_ONCE(cpu->removing, true);
	__f3rp70_m3cpu_event_mask_irq_locked(cpu);
	__f3rp70_m3cpu_event_wake_all_cmds_locked(cpu);
	mutex_unlock(&cpu->lock);
	mutex_unlock(&f3rp70_m3cpu_registry_lock);
}

int f3rp70_m3cpu_get_active(struct f3rp70_m3cpu **cpu)
{
	struct f3rp70_m3cpu *inst;

	if (!cpu)
		return -EINVAL;
	*cpu = NULL;

	mutex_lock(&f3rp70_m3cpu_registry_lock);
	inst = f3rp70_m3cpu_registered;
	if (!inst || !try_module_get(THIS_MODULE)) {
		mutex_unlock(&f3rp70_m3cpu_registry_lock);
		return -ENODEV;
	}
	kref_get(&inst->ref);
	mutex_unlock(&f3rp70_m3cpu_registry_lock);

	*cpu = inst;
	return 0;
}
EXPORT_SYMBOL_GPL(f3rp70_m3cpu_get_active);

void f3rp70_m3cpu_put(struct f3rp70_m3cpu *cpu)
{
	if (!cpu)
		return;
	kref_put(&cpu->ref, __f3rp70_m3cpu_driver_free);
	module_put(THIS_MODULE);
}
EXPORT_SYMBOL_GPL(f3rp70_m3cpu_put);

int f3rp70_m3cpu_send_mcom_event(struct f3rp70_m3cpu *cpu,
				 unsigned int target_slot, u16 req_id)
{
	int ret;

	if (!cpu || target_slot < 1U || target_slot > F3RP70_M3CPU_SLOTS)
		return -EINVAL;

	mutex_lock(&cpu->lock);
	if (cpu->removing)
		ret = -ENODEV;
	else
		ret = __f3rp70_m3cpu_event_send_mcom(cpu, target_slot, req_id);
	mutex_unlock(&cpu->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_m3cpu_send_mcom_event);
