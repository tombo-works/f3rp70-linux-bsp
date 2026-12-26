// SPDX-License-Identifier: GPL-2.0-only
/* Copyright (C) 2026 Tombo Works */

#include <linux/atomic.h>
#include <linux/bits.h>
#include <linux/errno.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/notifier.h>

#include "f3rp70_bus_internal.h"

int f3rp70_bus_io_lr_dummy_read(struct f3rp70_bus *bus)
{
	int ret;

	if (!bus)
		return -EINVAL;
	ret = __f3rp70_bus_lock_live(bus);
	if (ret)
		return ret;
	ret = f3rp70_bus_subunit_lr_dummy_read(&bus->ops);
	mutex_unlock(&bus->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_bus_io_lr_dummy_read);

int f3rp70_bus_io_probe_stray_lr(struct f3rp70_bus *bus,
				 unsigned int *unit_mask_out)
{
	int ret;

	if (!bus || !unit_mask_out)
		return -EINVAL;
	ret = __f3rp70_bus_lock_live(bus);
	if (ret)
		return ret;
	ret = f3rp70_bus_subunit_probe_stray_lr(&bus->ops,
						bus->system.self_slot,
						unit_mask_out);
	mutex_unlock(&bus->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_bus_io_probe_stray_lr);

int f3rp70_bus_subunit_scan(struct f3rp70_bus *bus, unsigned int unit,
			    bool *changed)
{
	bool updated = false;
	int ret;

	if (!bus || unit < 1U || unit >= F3RP70_BUS_UNITS)
		return -EINVAL;
	ret = __f3rp70_bus_lock_live(bus);
	if (ret)
		return ret;
	if (bus->system.cpuno != F3RP70_BUS_PRIMARY_CPUNO) {
		mutex_unlock(&bus->lock);
		return -EACCES;
	}
	ret = f3rp70_bus_subunit_scan_unit(&bus->ops, unit, &bus->maf_cache,
					   &updated);
	if (updated)
		atomic_inc(&bus->iot_gen);
	mutex_unlock(&bus->lock);

	if (changed)
		*changed = updated;

	/*
	 * Notify subscribers strictly after releasing bus->lock so handlers
	 * (e.g. f3rp70-m3cpu COD_SUBU remote sends) never deadlock on bus->lock.
	 */
	if (updated)
		blocking_notifier_call_chain(&bus->iot_notifier,
					     BIT(unit), NULL);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_bus_subunit_scan);

int f3rp70_bus_subunit_sync_addon(struct f3rp70_bus *bus, unsigned int unit,
				  bool *changed)
{
	bool updated = false;
	int ret;

	if (!bus || unit >= F3RP70_BUS_UNITS)
		return -EINVAL;
	ret = __f3rp70_bus_lock_live(bus);
	if (ret)
		return ret;
	if (bus->system.cpuno == F3RP70_BUS_PRIMARY_CPUNO) {
		mutex_unlock(&bus->lock);
		return -EACCES;
	}
	ret = f3rp70_bus_subunit_sync_unit(&bus->ops, unit, &updated);
	if (updated)
		atomic_inc(&bus->iot_gen);
	mutex_unlock(&bus->lock);

	if (changed)
		*changed = updated;
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_bus_subunit_sync_addon);

u32 f3rp70_bus_iot_generation(struct f3rp70_bus *bus)
{
	if (!bus)
		return 0U;
	return (u32)atomic_read(&bus->iot_gen);
}
EXPORT_SYMBOL_GPL(f3rp70_bus_iot_generation);

int f3rp70_bus_register_iot_notifier(struct f3rp70_bus *bus,
				     struct notifier_block *nb)
{
	int ret;

	if (!bus || !nb)
		return -EINVAL;
	/*
	 * Register before checking bus->live so bus->iot_notifier.rwsem and
	 * bus->lock never nest in opposite order (notifier callbacks invoke
	 * sleepable bus APIs that acquire bus->lock).
	 */
	ret = blocking_notifier_chain_register(&bus->iot_notifier, nb);
	if (ret)
		return ret;
	ret = __f3rp70_bus_lock_live(bus);
	if (ret) {
		blocking_notifier_chain_unregister(&bus->iot_notifier, nb);
		return ret;
	}
	mutex_unlock(&bus->lock);
	return 0;
}
EXPORT_SYMBOL_GPL(f3rp70_bus_register_iot_notifier);

int f3rp70_bus_unregister_iot_notifier(struct f3rp70_bus *bus,
				       struct notifier_block *nb)
{
	if (!bus || !nb)
		return -EINVAL;
	return blocking_notifier_chain_unregister(&bus->iot_notifier, nb);
}
EXPORT_SYMBOL_GPL(f3rp70_bus_unregister_iot_notifier);
