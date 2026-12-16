// SPDX-License-Identifier: GPL-2.0-only
/* Copyright (C) 2026 Tombo Works */

#include <linux/errno.h>
#include <linux/module.h>
#include <linux/mutex.h>

#include "f3rp70_bus_internal.h"

int f3rp70_bus_cpu_read8(struct f3rp70_bus *bus, unsigned int offset,
			 u8 *value)
{
	int ret;

	if (!bus || !value)
		return -EINVAL;
	ret = __f3rp70_bus_lock_live(bus);
	if (ret)
		return ret;
	ret = f3rp70_bus_cpu_com_read8(&bus->ops, offset, value);
	mutex_unlock(&bus->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_bus_cpu_read8);

int f3rp70_bus_cpu_read16(struct f3rp70_bus *bus, unsigned int offset,
			  u16 *value)
{
	int ret;

	if (!bus || !value)
		return -EINVAL;
	ret = __f3rp70_bus_lock_live(bus);
	if (ret)
		return ret;
	ret = f3rp70_bus_cpu_com_read16(&bus->ops, offset, value);
	mutex_unlock(&bus->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_bus_cpu_read16);

int f3rp70_bus_cpu_write8(struct f3rp70_bus *bus, unsigned int offset,
			  u8 value)
{
	int ret;

	if (!bus)
		return -EINVAL;
	ret = __f3rp70_bus_lock_live(bus);
	if (ret)
		return ret;
	ret = f3rp70_bus_cpu_com_write8(&bus->ops, offset, value);
	mutex_unlock(&bus->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_bus_cpu_write8);

int f3rp70_bus_cpu_write16(struct f3rp70_bus *bus, unsigned int offset,
			   u16 value)
{
	int ret;

	if (!bus)
		return -EINVAL;
	ret = __f3rp70_bus_lock_live(bus);
	if (ret)
		return ret;
	ret = f3rp70_bus_cpu_com_write16(&bus->ops, offset, value);
	mutex_unlock(&bus->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_bus_cpu_write16);

int f3rp70_bus_cpu_ack(struct f3rp70_bus *bus)
{
	int ret;

	if (!bus)
		return -EINVAL;
	ret = __f3rp70_bus_lock_live(bus);
	if (ret)
		return ret;
	ret = f3rp70_bus_cpu_com_ack(&bus->ops);
	mutex_unlock(&bus->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_bus_cpu_ack);

int f3rp70_bus_cpu_signal_slot(struct f3rp70_bus *bus,
			       unsigned int target_slot)
{
	int ret;

	if (!bus || !target_slot || target_slot > F3RP70_BUS_CPU_SLOTS)
		return -EINVAL;
	ret = __f3rp70_bus_lock_live(bus);
	if (ret)
		return ret;
	if (target_slot != bus->system.self_slot &&
	    !bus->system.cpuad[target_slot - 1])
		ret = -ENODEV;
	else
		ret = f3rp70_bus_cpu_com_signal_slot(&bus->ops,
						     bus->system.self_slot,
						     target_slot);
	mutex_unlock(&bus->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_bus_cpu_signal_slot);

int f3rp70_bus_cpu_remote_read16(struct f3rp70_bus *bus,
				 unsigned int target_slot,
				 unsigned int offset, u16 *buf,
				 unsigned int words)
{
	int ret;

	if (!bus || !buf || !target_slot ||
	    target_slot > F3RP70_BUS_CPU_SLOTS)
		return -EINVAL;
	ret = __f3rp70_bus_lock_live(bus);
	if (ret)
		return ret;
	if (target_slot == bus->system.self_slot)
		ret = -EINVAL;
	else
		ret = f3rp70_bus_cpu_com_remote_read16(&bus->ops,
						       bus->system.cpuad[target_slot - 1],
						       offset, buf, words);
	mutex_unlock(&bus->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_bus_cpu_remote_read16);

int f3rp70_bus_cpu_remote_write16(struct f3rp70_bus *bus,
				  unsigned int target_slot,
				  unsigned int offset, const u16 *buf,
				  unsigned int words)
{
	int ret;

	if (!bus || !buf || !target_slot ||
	    target_slot > F3RP70_BUS_CPU_SLOTS)
		return -EINVAL;
	ret = __f3rp70_bus_lock_live(bus);
	if (ret)
		return ret;
	if (target_slot == bus->system.self_slot)
		ret = -EINVAL;
	else
		ret = f3rp70_bus_cpu_com_remote_write16(&bus->ops,
							bus->system.cpuad[target_slot - 1],
							offset, buf, words);
	mutex_unlock(&bus->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_bus_cpu_remote_write16);

int f3rp70_bus_cpu_cra_read16(struct f3rp70_bus *bus,
			      unsigned int target_slot,
			      unsigned int word_offset, u16 *buf,
			      unsigned int words)
{
	int ret;

	if (!bus || !buf || !target_slot ||
	    target_slot > F3RP70_BUS_CPU_SLOTS)
		return -EINVAL;
	ret = __f3rp70_bus_lock_live(bus);
	if (ret)
		return ret;
	ret = f3rp70_bus_cpu_com_cra_read16(&bus->ops,
					    bus->system.self_slot,
					    target_slot,
					    bus->system.cpuad[target_slot - 1],
					    word_offset, buf, words);
	mutex_unlock(&bus->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_bus_cpu_cra_read16);

int f3rp70_bus_cpu_cra_write16(struct f3rp70_bus *bus,
			       unsigned int target_slot,
			       unsigned int word_offset, const u16 *buf,
			       unsigned int words)
{
	int ret;

	if (!bus || !buf || !target_slot ||
	    target_slot > F3RP70_BUS_CPU_SLOTS)
		return -EINVAL;
	ret = __f3rp70_bus_lock_live(bus);
	if (ret)
		return ret;
	ret = f3rp70_bus_cpu_com_cra_write16(&bus->ops,
					     bus->system.self_slot,
					     target_slot,
					     bus->system.cpuad[target_slot - 1],
					     word_offset, buf, words);
	mutex_unlock(&bus->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_bus_cpu_cra_write16);

int f3rp70_bus_cpu_cca_write_req(struct f3rp70_bus *bus,
				 unsigned int target_slot,
				 const u8 *buf, size_t len)
{
	int ret;

	if (!bus || !buf || !target_slot ||
	    target_slot > F3RP70_BUS_CPU_SLOTS ||
	    !len || len > F3RP70_BUS_CPU_CCA_BUF_SIZE)
		return -EINVAL;
	ret = __f3rp70_bus_lock_live(bus);
	if (ret)
		return ret;
	ret = f3rp70_bus_cpu_com_cca_write_req(&bus->ops, target_slot,
					       buf, len);
	mutex_unlock(&bus->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_bus_cpu_cca_write_req);

int f3rp70_bus_cpu_cca_read_res_size(struct f3rp70_bus *bus,
				     unsigned int target_slot, u16 *data_size)
{
	int ret;

	if (!bus || !data_size || !target_slot ||
	    target_slot > F3RP70_BUS_CPU_SLOTS)
		return -EINVAL;
	ret = __f3rp70_bus_lock_live(bus);
	if (ret)
		return ret;
	ret = f3rp70_bus_cpu_com_cca_read_res_size(&bus->ops, target_slot,
						   data_size);
	mutex_unlock(&bus->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_bus_cpu_cca_read_res_size);

int f3rp70_bus_cpu_cca_read_res(struct f3rp70_bus *bus,
				unsigned int target_slot,
				u8 *buf, size_t len)
{
	int ret;

	if (!bus || !buf || !target_slot ||
	    target_slot > F3RP70_BUS_CPU_SLOTS ||
	    !len || len > F3RP70_BUS_CPU_CCA_BUF_SIZE)
		return -EINVAL;
	ret = __f3rp70_bus_lock_live(bus);
	if (ret)
		return ret;
	ret = f3rp70_bus_cpu_com_cca_read_res(&bus->ops, target_slot, buf, len);
	mutex_unlock(&bus->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_bus_cpu_cca_read_res);

int f3rp70_bus_cpu_cca_set_flags(struct f3rp70_bus *bus,
				 unsigned int target_slot, u8 end_flag,
				 u8 res_flag, u8 req_flag)
{
	int ret;

	if (!bus || !target_slot || target_slot > F3RP70_BUS_CPU_SLOTS)
		return -EINVAL;
	ret = __f3rp70_bus_lock_live(bus);
	if (ret)
		return ret;
	ret = f3rp70_bus_cpu_com_cca_set_flags(&bus->ops, target_slot,
					       end_flag, res_flag, req_flag);
	mutex_unlock(&bus->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_bus_cpu_cca_set_flags);

int f3rp70_bus_cpu_cca_read_res_flag(struct f3rp70_bus *bus,
				     unsigned int target_slot, u8 *res_flag)
{
	int ret;

	if (!bus || !res_flag || !target_slot ||
	    target_slot > F3RP70_BUS_CPU_SLOTS)
		return -EINVAL;
	ret = __f3rp70_bus_lock_live(bus);
	if (ret)
		return ret;
	ret = f3rp70_bus_cpu_com_cca_read_res_flag(&bus->ops, target_slot,
						   res_flag);
	mutex_unlock(&bus->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_bus_cpu_cca_read_res_flag);

int f3rp70_bus_cpu_cca_read_req_flag(struct f3rp70_bus *bus,
				     unsigned int target_slot, u8 *req_flag)
{
	int ret;

	if (!bus || !req_flag || !target_slot ||
	    target_slot > F3RP70_BUS_CPU_SLOTS)
		return -EINVAL;
	ret = __f3rp70_bus_lock_live(bus);
	if (ret)
		return ret;
	ret = f3rp70_bus_cpu_com_cca_read_req_flag(&bus->ops, target_slot,
						   req_flag);
	mutex_unlock(&bus->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_bus_cpu_cca_read_req_flag);

int f3rp70_bus_cpu_cca_read_req(struct f3rp70_bus *bus,
				unsigned int target_slot, size_t offset,
				u8 *buf, size_t len)
{
	int ret;

	if (!bus || !buf || !target_slot ||
	    target_slot > F3RP70_BUS_CPU_SLOTS ||
	    offset >= F3RP70_BUS_CPU_CCA_BUF_SIZE ||
	    !len || len > F3RP70_BUS_CPU_CCA_BUF_SIZE - offset)
		return -EINVAL;
	ret = __f3rp70_bus_lock_live(bus);
	if (ret)
		return ret;
	ret = f3rp70_bus_cpu_com_cca_read_req(&bus->ops, target_slot, offset,
					      buf, len);
	mutex_unlock(&bus->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_bus_cpu_cca_read_req);

int f3rp70_bus_cpu_cca_write_res(struct f3rp70_bus *bus,
				 unsigned int target_slot,
				 const u8 *buf, size_t len)
{
	int ret;

	if (!bus || !buf || !target_slot ||
	    target_slot > F3RP70_BUS_CPU_SLOTS ||
	    !len || len > F3RP70_BUS_CPU_CCA_BUF_SIZE)
		return -EINVAL;
	ret = __f3rp70_bus_lock_live(bus);
	if (ret)
		return ret;
	ret = f3rp70_bus_cpu_com_cca_write_res(&bus->ops, target_slot,
					       buf, len);
	mutex_unlock(&bus->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_bus_cpu_cca_write_res);

int f3rp70_bus_cpu_cca_complete_res(struct f3rp70_bus *bus,
				    unsigned int target_slot)
{
	int ret;

	if (!bus || !target_slot || target_slot > F3RP70_BUS_CPU_SLOTS)
		return -EINVAL;
	ret = __f3rp70_bus_lock_live(bus);
	if (ret)
		return ret;
	ret = f3rp70_bus_cpu_com_cca_complete_res(&bus->ops, target_slot);
	mutex_unlock(&bus->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_bus_cpu_cca_complete_res);

int f3rp70_bus_cpu_read_factors(struct f3rp70_bus *bus, u16 *err_factor,
				u16 *alm_factors)
{
	int ret;

	if (!bus || (!err_factor && !alm_factors))
		return -EINVAL;
	ret = __f3rp70_bus_lock_live(bus);
	if (ret)
		return ret;
	ret = f3rp70_bus_cpu_com_read_factors(&bus->ops, err_factor,
					      alm_factors);
	mutex_unlock(&bus->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_bus_cpu_read_factors);

int f3rp70_bus_cpu_set_progrun(struct f3rp70_bus *bus, bool running)
{
	int ret;

	if (!bus)
		return -EINVAL;
	ret = __f3rp70_bus_lock_live(bus);
	if (ret)
		return ret;
	ret = f3rp70_bus_cpu_com_set_progrun(&bus->ops, running);
	mutex_unlock(&bus->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_bus_cpu_set_progrun);

int f3rp70_bus_cpu_set_irq_table(struct f3rp70_bus *bus,
				 unsigned int slot, int qid)
{
	int ret;

	if (!bus)
		return -EINVAL;
	ret = __f3rp70_bus_lock_live(bus);
	if (ret)
		return ret;
	ret = f3rp70_bus_irq_table_write_cpu(&bus->ops, slot, qid);
	mutex_unlock(&bus->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_bus_cpu_set_irq_table);
