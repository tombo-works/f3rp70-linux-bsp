// SPDX-License-Identifier: GPL-2.0-only
/* Copyright (C) 2026 Tombo Works */

#include <linux/device.h>
#include <linux/errno.h>
#include <linux/kref.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/slab.h>

#include "f3rp70_bus_internal.h"

/* Lock order: f3rp70_bus_registry_lock -> bus->lock. */
static DEFINE_MUTEX(f3rp70_bus_registry_lock);
static struct f3rp70_bus *f3rp70_bus_registered;

static void f3rp70_bus_release(struct kref *ref)
{
	struct f3rp70_bus *bus = container_of(ref, struct f3rp70_bus, ref);

	put_device(bus->dev);
	mutex_destroy(&bus->dma_lock);
	mutex_destroy(&bus->lock);
	kfree(bus);
}

int f3rp70_bus_get(struct device *supplier, struct f3rp70_bus **bus)
{
	int ret = -EPROBE_DEFER;

	if (!supplier || !bus)
		return -EINVAL;
	*bus = NULL;
	mutex_lock(&f3rp70_bus_registry_lock);
	if (f3rp70_bus_registered && f3rp70_bus_registered->dev == supplier) {
		if (!try_module_get(THIS_MODULE)) {
			ret = -ENODEV;
		} else {
			*bus = f3rp70_bus_registered;
			kref_get(&(*bus)->ref);
			ret = 0;
		}
	}
	mutex_unlock(&f3rp70_bus_registry_lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_bus_get);

int f3rp70_bus_get_active(struct f3rp70_bus **bus)
{
	int ret = -ENODEV;

	if (!bus)
		return -EINVAL;
	*bus = NULL;
	mutex_lock(&f3rp70_bus_registry_lock);
	if (f3rp70_bus_registered && try_module_get(THIS_MODULE)) {
		*bus = f3rp70_bus_registered;
		kref_get(&(*bus)->ref);
		ret = 0;
	}
	mutex_unlock(&f3rp70_bus_registry_lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_bus_get_active);

void __f3rp70_bus_put_internal(struct f3rp70_bus *bus)
{
	if (bus)
		kref_put(&bus->ref, f3rp70_bus_release);
}

void f3rp70_bus_put(struct f3rp70_bus *bus)
{
	if (!bus)
		return;
	kref_put(&bus->ref, f3rp70_bus_release);
	module_put(THIS_MODULE);
}
EXPORT_SYMBOL_GPL(f3rp70_bus_put);

int __f3rp70_bus_publish(struct f3rp70_bus *bus)
{
	unsigned long flags;

	mutex_lock(&f3rp70_bus_registry_lock);
	if (f3rp70_bus_registered) {
		mutex_unlock(&f3rp70_bus_registry_lock);
		return -EBUSY;
	}
	mutex_lock(&bus->lock);
	bus->live = true;
	raw_spin_lock_irqsave(&bus->wdt_lock, flags);
	bus->wdt_live = true;
	raw_spin_unlock_irqrestore(&bus->wdt_lock, flags);
	mutex_unlock(&bus->lock);
	mutex_lock(&bus->dma_lock);
	bus->dma_live = true;
	mutex_unlock(&bus->dma_lock);
	f3rp70_bus_registered = bus;
	mutex_unlock(&f3rp70_bus_registry_lock);
	return 0;
}

void __f3rp70_bus_unpublish(struct f3rp70_bus *bus)
{
	unsigned long flags;

	mutex_lock(&f3rp70_bus_registry_lock);
	if (f3rp70_bus_registered == bus)
		f3rp70_bus_registered = NULL;
	mutex_lock(&bus->lock);
	raw_spin_lock_irqsave(&bus->wdt_lock, flags);
	bus->wdt_live = false;
	raw_spin_unlock_irqrestore(&bus->wdt_lock, flags);
	bus->live = false;
	mutex_unlock(&bus->lock);
	mutex_lock(&bus->dma_lock);
	bus->dma_live = false;
	mutex_unlock(&bus->dma_lock);
	mutex_unlock(&f3rp70_bus_registry_lock);
}

int f3rp70_bus_get_system(struct f3rp70_bus *bus,
			  struct f3rp70_bus_system *system)
{
	int ret;

	if (!bus || !system)
		return -EINVAL;
	ret = __f3rp70_bus_lock_live(bus);
	if (ret)
		return ret;
	*system = bus->system;
	mutex_unlock(&bus->lock);
	return 0;
}
EXPORT_SYMBOL_GPL(f3rp70_bus_get_system);

int f3rp70_bus_read_modules(struct f3rp70_bus *bus, unsigned int unit,
			    unsigned int first_slot, unsigned int count,
			    struct f3rp70_bus_module_info *modules)
{
	unsigned int i;
	int ret;

	if (!bus || !modules || !count || !first_slot ||
	    first_slot > F3RP70_BUS_SLOTS ||
	    count > F3RP70_BUS_SLOTS - first_slot + 1 ||
	    unit >= F3RP70_BUS_UNITS)
		return -EINVAL;

	ret = __f3rp70_bus_lock_live(bus);
	if (ret)
		return ret;
	for (i = 0; i < count; i++) {
		ret = f3rp70_bus_access_read_module_raw(&bus->ops, unit,
							first_slot + i,
							&modules[i]);
		if (ret)
			break;
	}
	mutex_unlock(&bus->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_bus_read_modules);

int f3rp70_bus_mark_module_prepared(struct f3rp70_bus *bus,
				    unsigned int unit, unsigned int slot)
{
	int ret;

	if (!bus)
		return -EINVAL;
	ret = __f3rp70_bus_lock_live(bus);
	if (ret)
		return ret;
	ret = f3rp70_bus_access_mark_prepared(&bus->ops, unit, slot);
	mutex_unlock(&bus->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_bus_mark_module_prepared);

int f3rp70_bus_io_read(struct f3rp70_bus *bus,
		       const struct f3rp70_bus_io_addr *addr,
		       void *data, unsigned int words)
{
	int ret;

	if (!bus || !addr || !data)
		return -EINVAL;
	ret = __f3rp70_bus_lock_live(bus);
	if (ret)
		return ret;
	ret = f3rp70_bus_access_io_read(&bus->ops, addr, data, words);
	mutex_unlock(&bus->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_bus_io_read);

int f3rp70_bus_io_write(struct f3rp70_bus *bus,
			const struct f3rp70_bus_io_addr *addr,
			const void *data, unsigned int words)
{
	int ret;

	if (!bus || !addr || !data)
		return -EINVAL;
	ret = __f3rp70_bus_lock_live(bus);
	if (ret)
		return ret;
	ret = f3rp70_bus_access_io_write(&bus->ops, addr, data, words);
	mutex_unlock(&bus->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_bus_io_write);

int f3rp70_bus_io_update_masked32(struct f3rp70_bus *bus,
				  const struct f3rp70_bus_io_addr *addr,
				  const u32 *data_mask_pairs,
				  unsigned int words)
{
	int ret;

	if (!bus || !addr || !data_mask_pairs)
		return -EINVAL;
	ret = __f3rp70_bus_lock_live(bus);
	if (ret)
		return ret;
	ret = f3rp70_bus_access_io_update_masked32(&bus->ops, addr,
						   data_mask_pairs, words);
	mutex_unlock(&bus->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_bus_io_update_masked32);

int f3rp70_bus_io_set_irq_table(struct f3rp70_bus *bus,
				unsigned int unit, unsigned int slot,
				const struct f3rp70_bus_io_irq_state *state)
{
	int ret;

	if (!bus || !state)
		return -EINVAL;
	ret = __f3rp70_bus_lock_live(bus);
	if (ret)
		return ret;
	ret = f3rp70_bus_irq_table_write_io(&bus->ops, unit, slot, state);
	mutex_unlock(&bus->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_bus_io_set_irq_table);

int f3rp70_bus_ras_read_control(struct f3rp70_bus *bus,
				enum f3rp70_bus_ras_source source, u8 *value)
{
	int ret;

	if (!bus || !value)
		return -EINVAL;
	ret = __f3rp70_bus_lock_live(bus);
	if (ret)
		return ret;
	ret = f3rp70_bus_access_ras_read_control(&bus->ops, source, value);
	mutex_unlock(&bus->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_bus_ras_read_control);

int f3rp70_bus_ras_write_control(struct f3rp70_bus *bus,
				 enum f3rp70_bus_ras_source source, u8 value)
{
	int ret;

	if (!bus)
		return -EINVAL;
	ret = __f3rp70_bus_lock_live(bus);
	if (ret)
		return ret;
	ret = f3rp70_bus_access_ras_write_control(&bus->ops, source, value);
	mutex_unlock(&bus->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_bus_ras_write_control);

int f3rp70_bus_ras_read_status(struct f3rp70_bus *bus,
			       enum f3rp70_bus_ras_source source, u8 *value)
{
	int ret;

	if (!bus || !value)
		return -EINVAL;
	ret = __f3rp70_bus_lock_live(bus);
	if (ret)
		return ret;
	ret = f3rp70_bus_access_ras_read_status(&bus->ops, source, value);
	mutex_unlock(&bus->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_bus_ras_read_status);

int f3rp70_bus_ras_write_status(struct f3rp70_bus *bus,
				enum f3rp70_bus_ras_source source, u8 value)
{
	int ret;

	if (!bus)
		return -EINVAL;
	ret = __f3rp70_bus_lock_live(bus);
	if (ret)
		return ret;
	ret = f3rp70_bus_access_ras_write_status(&bus->ops, source, value);
	mutex_unlock(&bus->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_bus_ras_write_status);

int f3rp70_bus_ras_read_alarm_control(struct f3rp70_bus *bus, u32 *value)
{
	int ret;

	if (!bus || !value)
		return -EINVAL;
	ret = __f3rp70_bus_lock_live(bus);
	if (ret)
		return ret;
	if (!bus->pl_icr_ready)
		ret = -ENODEV;
	else
		ret = f3rp70_bus_access_ras_read_alarm_control(&bus->ops,
							       value);
	mutex_unlock(&bus->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_bus_ras_read_alarm_control);

int f3rp70_bus_ras_write_alarm_control(struct f3rp70_bus *bus, u32 value)
{
	int ret;

	if (!bus)
		return -EINVAL;
	ret = __f3rp70_bus_lock_live(bus);
	if (ret)
		return ret;
	if (!bus->pl_icr_ready)
		ret = -ENODEV;
	else
		ret = f3rp70_bus_access_ras_write_alarm_control(&bus->ops,
								value);
	mutex_unlock(&bus->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_bus_ras_write_alarm_control);

int f3rp70_bus_ras_read_alarm_status(struct f3rp70_bus *bus, u32 *value)
{
	int ret;

	if (!bus || !value)
		return -EINVAL;
	ret = __f3rp70_bus_lock_live(bus);
	if (ret)
		return ret;
	if (!bus->pl_icr_ready)
		ret = -ENODEV;
	else
		ret = f3rp70_bus_access_ras_read_alarm_status(&bus->ops, value);
	mutex_unlock(&bus->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_bus_ras_read_alarm_status);

int f3rp70_bus_ras_write_alarm_status(struct f3rp70_bus *bus, u32 value)
{
	int ret;

	if (!bus)
		return -EINVAL;
	ret = __f3rp70_bus_lock_live(bus);
	if (ret)
		return ret;
	if (!bus->pl_icr_ready)
		ret = -ENODEV;
	else
		ret = f3rp70_bus_access_ras_write_alarm_status(&bus->ops,
							       value);
	mutex_unlock(&bus->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_bus_ras_write_alarm_status);

int f3rp70_bus_ras_reset(struct f3rp70_bus *bus)
{
	int ret;

	if (!bus)
		return -EINVAL;
	ret = __f3rp70_bus_lock_live(bus);
	if (ret)
		return ret;
	if (bus->system.cpuno != F3RP70_BUS_PRIMARY_CPUNO)
		ret = -EACCES;
	else
		ret = f3rp70_bus_access_ras_reset(&bus->ops);
	mutex_unlock(&bus->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_bus_ras_reset);

int f3rp70_bus_ras_read_cpu_status(struct f3rp70_bus *bus,
				   unsigned int target_slot, u8 *status)
{
	int ret;

	if (!bus || !status || !target_slot ||
	    target_slot > F3RP70_BUS_CPU_SLOTS)
		return -EINVAL;
	ret = __f3rp70_bus_lock_live(bus);
	if (ret)
		return ret;
	ret = f3rp70_bus_access_ras_read_cpu_status(&bus->ops, target_slot,
						    status);
	mutex_unlock(&bus->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_bus_ras_read_cpu_status);

int f3rp70_bus_ras_send_cpu_fail(struct f3rp70_bus *bus,
				 unsigned int target_slot)
{
	int ret;

	if (!bus || !target_slot || target_slot > F3RP70_BUS_CPU_SLOTS)
		return -EINVAL;
	ret = __f3rp70_bus_lock_live(bus);
	if (ret)
		return ret;
	ret = f3rp70_bus_access_ras_send_cpu_fail(&bus->ops, target_slot);
	mutex_unlock(&bus->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_bus_ras_send_cpu_fail);

int f3rp70_bus_ras_assert_system_fail(struct f3rp70_bus *bus)
{
	int ret;

	if (!bus)
		return -EINVAL;
	ret = __f3rp70_bus_lock_live(bus);
	if (ret)
		return ret;
	ret = f3rp70_bus_access_ras_assert_system_fail(&bus->ops);
	mutex_unlock(&bus->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_bus_ras_assert_system_fail);

int f3rp70_bus_ras_read_lr_status(struct f3rp70_bus *bus, unsigned int slot,
				  u32 *status)
{
	int ret;

	if (!bus || !status || !slot || slot > F3RP70_BUS_SLOTS)
		return -EINVAL;
	ret = __f3rp70_bus_lock_live(bus);
	if (ret)
		return ret;
	ret = f3rp70_bus_access_ras_read_lr_status(&bus->ops, slot, status);
	mutex_unlock(&bus->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_bus_ras_read_lr_status);

int f3rp70_bus_wdt_start(struct f3rp70_bus *bus, bool reset_on_timeout)
{
	unsigned long flags;
	int ret = 0;

	if (!bus)
		return -EINVAL;
	raw_spin_lock_irqsave(&bus->wdt_lock, flags);
	if (!bus->wdt_live)
		ret = -ENODEV;
	else
		f3rp70_bus_access_wdt_start(&bus->ops, reset_on_timeout);
	raw_spin_unlock_irqrestore(&bus->wdt_lock, flags);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_bus_wdt_start);

int f3rp70_bus_wdt_stop(struct f3rp70_bus *bus)
{
	unsigned long flags;
	int ret = 0;

	if (!bus)
		return -EINVAL;
	raw_spin_lock_irqsave(&bus->wdt_lock, flags);
	if (!bus->wdt_live)
		ret = -ENODEV;
	else
		f3rp70_bus_access_wdt_stop(&bus->ops);
	raw_spin_unlock_irqrestore(&bus->wdt_lock, flags);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_bus_wdt_stop);

int f3rp70_bus_wdt_kick(struct f3rp70_bus *bus)
{
	unsigned long flags;
	int ret = 0;

	if (!bus)
		return -EINVAL;
	raw_spin_lock_irqsave(&bus->wdt_lock, flags);
	if (!bus->wdt_live)
		ret = -ENODEV;
	else
		f3rp70_bus_access_wdt_kick(&bus->ops);
	raw_spin_unlock_irqrestore(&bus->wdt_lock, flags);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_bus_wdt_kick);
