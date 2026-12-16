// SPDX-License-Identifier: GPL-2.0-only
/* Copyright (C) 2026 Tombo Works */

#include <linux/errno.h>
#include <linux/export.h>
#include <linux/kref.h>
#include <linux/module.h>
#include <linux/mutex.h>

#include "f3rp70_m3dev_internal.h"

/* Lock order: f3rp70_m3dev_registry_lock -> dev->lock -> sram/bus lock. */
static DEFINE_MUTEX(f3rp70_m3dev_registry_lock);
static struct f3rp70_m3dev *f3rp70_m3dev_registered;

int __f3rp70_m3dev_publish(struct f3rp70_m3dev *dev)
{
	int ret = 0;

	mutex_lock(&f3rp70_m3dev_registry_lock);
	if (f3rp70_m3dev_registered) {
		ret = -EBUSY;
	} else {
		mutex_lock(&dev->lock);
		dev->live = true;
		mutex_unlock(&dev->lock);
		f3rp70_m3dev_registered = dev;
	}
	mutex_unlock(&f3rp70_m3dev_registry_lock);
	return ret;
}

void __f3rp70_m3dev_unpublish(struct f3rp70_m3dev *dev)
{
	mutex_lock(&f3rp70_m3dev_registry_lock);
	if (f3rp70_m3dev_registered == dev)
		f3rp70_m3dev_registered = NULL;
	mutex_lock(&dev->lock);
	dev->live = false;
	mutex_unlock(&dev->lock);
	mutex_unlock(&f3rp70_m3dev_registry_lock);
}

int f3rp70_m3dev_get_active(struct f3rp70_m3dev **dev)
{
	struct f3rp70_m3dev *inst;

	if (!dev)
		return -EINVAL;
	*dev = NULL;

	mutex_lock(&f3rp70_m3dev_registry_lock);
	inst = f3rp70_m3dev_registered;
	if (!inst || !try_module_get(THIS_MODULE)) {
		mutex_unlock(&f3rp70_m3dev_registry_lock);
		return -ENODEV;
	}
	kref_get(&inst->ref);
	mutex_unlock(&f3rp70_m3dev_registry_lock);

	*dev = inst;
	return 0;
}
EXPORT_SYMBOL_GPL(f3rp70_m3dev_get_active);

void f3rp70_m3dev_put(struct f3rp70_m3dev *dev)
{
	if (!dev)
		return;
	kref_put(&dev->ref, __f3rp70_m3dev_driver_free);
	module_put(THIS_MODULE);
}
EXPORT_SYMBOL_GPL(f3rp70_m3dev_put);

int f3rp70_m3dev_read_internal_relay(struct f3rp70_m3dev *dev,
				     s32 no, s32 num, u16 *out)
{
	int ret;

	if (!dev || !out)
		return -EINVAL;
	mutex_lock(&dev->lock);
	ret = dev->live ?
	      f3rp70_m3dev_table_read_relay(&dev->layout, &dev->io, no, num, out) :
	      -ENODEV;
	mutex_unlock(&dev->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_m3dev_read_internal_relay);

int f3rp70_m3dev_write_internal_relay(struct f3rp70_m3dev *dev,
				      s32 no, s32 num, const u16 *in)
{
	int ret;

	if (!dev || !in)
		return -EINVAL;
	mutex_lock(&dev->lock);
	ret = dev->live ?
	      f3rp70_m3dev_table_write_relay(&dev->layout, &dev->io, no, num, in) :
	      -ENODEV;
	mutex_unlock(&dev->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_m3dev_write_internal_relay);

int f3rp70_m3dev_read_internal_relay_b(struct f3rp70_m3dev *dev,
				       s32 no, s32 num, u8 *out)
{
	int ret;

	if (!dev || !out)
		return -EINVAL;
	mutex_lock(&dev->lock);
	ret = dev->live ?
	      f3rp70_m3dev_table_read_relay_b(&dev->layout, &dev->io, no, num, out) :
	      -ENODEV;
	mutex_unlock(&dev->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_m3dev_read_internal_relay_b);

int f3rp70_m3dev_write_internal_relay_b(struct f3rp70_m3dev *dev,
					s32 no, s32 num, const u8 *in)
{
	int ret;

	if (!dev || !in)
		return -EINVAL;
	mutex_lock(&dev->lock);
	ret = dev->live ?
	      f3rp70_m3dev_table_write_relay_b(&dev->layout, &dev->io, no, num, in) :
	      -ENODEV;
	mutex_unlock(&dev->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_m3dev_write_internal_relay_b);

int f3rp70_m3dev_read_internal_reg(struct f3rp70_m3dev *dev,
				   s32 no, s32 num, u16 *out)
{
	int ret;

	if (!dev || !out)
		return -EINVAL;
	mutex_lock(&dev->lock);
	ret = dev->live ?
	      f3rp70_m3dev_table_read_reg(&dev->layout, &dev->io, no, num, out) :
	      -ENODEV;
	mutex_unlock(&dev->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_m3dev_read_internal_reg);

int f3rp70_m3dev_write_internal_reg(struct f3rp70_m3dev *dev,
				    s32 no, s32 num, const u16 *in)
{
	int ret;

	if (!dev || !in)
		return -EINVAL;
	mutex_lock(&dev->lock);
	ret = dev->live ?
	      f3rp70_m3dev_table_write_reg(&dev->layout, &dev->io, no, num, in) :
	      -ENODEV;
	mutex_unlock(&dev->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_m3dev_write_internal_reg);

int f3rp70_m3dev_read_com_relay(struct f3rp70_m3dev *dev,
				s32 no, s32 num, u16 *out)
{
	int ret;

	if (!dev || !out)
		return -EINVAL;
	mutex_lock(&dev->lock);
	ret = dev->live ?
	      f3rp70_m3dev_shared_read_relay(&dev->shared_layout,
					     &dev->shared_io, no, num, out) :
	      -ENODEV;
	mutex_unlock(&dev->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_m3dev_read_com_relay);

int f3rp70_m3dev_write_com_relay(struct f3rp70_m3dev *dev,
				 s32 no, s32 num, const u16 *in)
{
	int ret;

	if (!dev || !in)
		return -EINVAL;
	mutex_lock(&dev->lock);
	ret = dev->live ?
	      f3rp70_m3dev_shared_write_relay(&dev->shared_layout,
					      &dev->shared_io, no, num, in) :
	      -ENODEV;
	mutex_unlock(&dev->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_m3dev_write_com_relay);

int f3rp70_m3dev_read_com_relay_b(struct f3rp70_m3dev *dev,
				  s32 no, s32 num, u8 *out)
{
	int ret;

	if (!dev || !out)
		return -EINVAL;
	mutex_lock(&dev->lock);
	ret = dev->live ?
	      f3rp70_m3dev_shared_read_relay_b(&dev->shared_layout,
					       &dev->shared_io, no, num, out) :
	      -ENODEV;
	mutex_unlock(&dev->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_m3dev_read_com_relay_b);

int f3rp70_m3dev_write_com_relay_b(struct f3rp70_m3dev *dev,
				   s32 no, s32 num, const u8 *in)
{
	int ret;

	if (!dev || !in)
		return -EINVAL;
	mutex_lock(&dev->lock);
	ret = dev->live ?
	      f3rp70_m3dev_shared_write_relay_b(&dev->shared_layout,
						&dev->shared_io, no, num, in) :
	      -ENODEV;
	mutex_unlock(&dev->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_m3dev_write_com_relay_b);

int f3rp70_m3dev_read_com_reg(struct f3rp70_m3dev *dev,
			      s32 no, s32 num, u16 *out)
{
	int ret;

	if (!dev || !out)
		return -EINVAL;
	mutex_lock(&dev->lock);
	ret = dev->live ?
	      f3rp70_m3dev_shared_read_reg(&dev->shared_layout,
					   &dev->shared_io, no, num, out) :
	      -ENODEV;
	mutex_unlock(&dev->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_m3dev_read_com_reg);

int f3rp70_m3dev_write_com_reg(struct f3rp70_m3dev *dev,
			       s32 no, s32 num, const u16 *in)
{
	int ret;

	if (!dev || !in)
		return -EINVAL;
	mutex_lock(&dev->lock);
	ret = dev->live ?
	      f3rp70_m3dev_shared_write_reg(&dev->shared_layout,
					    &dev->shared_io, no, num, in) :
	      -ENODEV;
	mutex_unlock(&dev->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_m3dev_write_com_reg);

int f3rp70_m3dev_set_link_config(struct f3rp70_m3dev *dev,
				 const u16 relay_count[F3RP70_M3DEV_LINK_SYSTEM_COUNT],
				 const u16 register_count[F3RP70_M3DEV_LINK_SYSTEM_COUNT])
{
	struct m3dev_link_config cfg;
	unsigned int i;

	if (!dev || !relay_count || !register_count)
		return -EINVAL;
	for (i = 0; i < F3RP70_M3DEV_LINK_SYSTEM_COUNT; i++) {
		cfg.relay_count[i] = relay_count[i];
		cfg.register_count[i] = register_count[i];
	}
	return __f3rp70_m3dev_driver_set_link_config(dev, &cfg);
}
EXPORT_SYMBOL_GPL(f3rp70_m3dev_set_link_config);

int f3rp70_m3dev_get_link_config(struct f3rp70_m3dev *dev,
				 u16 relay_count[F3RP70_M3DEV_LINK_SYSTEM_COUNT],
				 u16 register_count[F3RP70_M3DEV_LINK_SYSTEM_COUNT])
{
	struct m3dev_link_config cfg;
	unsigned int i;
	int ret;

	if (!dev || !relay_count || !register_count)
		return -EINVAL;
	ret = __f3rp70_m3dev_driver_get_link_config(dev, &cfg);
	if (ret)
		return ret;
	for (i = 0; i < F3RP70_M3DEV_LINK_SYSTEM_COUNT; i++) {
		relay_count[i] = cfg.relay_count[i];
		register_count[i] = cfg.register_count[i];
	}
	return 0;
}
EXPORT_SYMBOL_GPL(f3rp70_m3dev_get_link_config);

int f3rp70_m3dev_read_link_relay(struct f3rp70_m3dev *dev,
				 s32 no, s32 num, u16 *out)
{
	int ret;

	if (!dev || !out)
		return -EINVAL;
	mutex_lock(&dev->lock);
	ret = dev->live ?
	      f3rp70_m3dev_link_read_relay(&dev->link_layout, dev->link_relay,
					   no, num, out) :
	      -ENODEV;
	mutex_unlock(&dev->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_m3dev_read_link_relay);

int f3rp70_m3dev_write_link_relay(struct f3rp70_m3dev *dev,
				  s32 no, s32 num, const u16 *in)
{
	int ret;

	if (!dev || !in)
		return -EINVAL;
	mutex_lock(&dev->lock);
	ret = dev->live ?
	      f3rp70_m3dev_link_write_relay(&dev->link_layout, dev->link_relay,
					    no, num, in) :
	      -ENODEV;
	mutex_unlock(&dev->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_m3dev_write_link_relay);

int f3rp70_m3dev_read_link_relay_b(struct f3rp70_m3dev *dev,
				   s32 no, s32 num, u8 *out)
{
	int ret;

	if (!dev || !out)
		return -EINVAL;
	mutex_lock(&dev->lock);
	ret = dev->live ?
	      f3rp70_m3dev_link_read_relay_b(&dev->link_layout, dev->link_relay,
					     no, num, out) :
	      -ENODEV;
	mutex_unlock(&dev->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_m3dev_read_link_relay_b);

int f3rp70_m3dev_write_link_relay_b(struct f3rp70_m3dev *dev,
				    s32 no, s32 num, const u8 *in)
{
	int ret;

	if (!dev || !in)
		return -EINVAL;
	mutex_lock(&dev->lock);
	ret = dev->live ?
	      f3rp70_m3dev_link_write_relay_b(&dev->link_layout,
					      dev->link_relay,
					      no, num, in) :
	      -ENODEV;
	mutex_unlock(&dev->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_m3dev_write_link_relay_b);

int f3rp70_m3dev_read_link_reg(struct f3rp70_m3dev *dev,
			       s32 no, s32 num, u16 *out)
{
	int ret;

	if (!dev || !out)
		return -EINVAL;
	mutex_lock(&dev->lock);
	ret = dev->live ?
	      f3rp70_m3dev_link_read_reg(&dev->link_layout, dev->link_reg,
					 no, num, out) :
	      -ENODEV;
	mutex_unlock(&dev->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_m3dev_read_link_reg);

int f3rp70_m3dev_write_link_reg(struct f3rp70_m3dev *dev,
				s32 no, s32 num, const u16 *in)
{
	int ret;

	if (!dev || !in)
		return -EINVAL;
	mutex_lock(&dev->lock);
	ret = dev->live ?
	      f3rp70_m3dev_link_write_reg(&dev->link_layout, dev->link_reg,
					  no, num, in) :
	      -ENODEV;
	mutex_unlock(&dev->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_m3dev_write_link_reg);
