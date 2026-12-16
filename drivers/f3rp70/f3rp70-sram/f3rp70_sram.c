// SPDX-License-Identifier: GPL-2.0-only
/* Copyright (C) 2026 Tombo Works */

#include <linux/device.h>
#include <linux/errno.h>
#include <linux/io.h>
#include <linux/kref.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/slab.h>

#include "f3rp70_sram_internal.h"

/* Lock order: f3rp70_sram_registry_lock -> sram->lock. */
static DEFINE_MUTEX(f3rp70_sram_registry_lock);
static struct f3rp70_sram *f3rp70_sram_registered;

static void f3rp70_sram_release(struct kref *ref)
{
	struct f3rp70_sram *sram = container_of(ref, struct f3rp70_sram, ref);

	put_device(sram->dev);
	mutex_destroy(&sram->lock);
	kfree(sram);
}

int f3rp70_sram_get(struct device *supplier, struct f3rp70_sram **sram)
{
	int ret = -EPROBE_DEFER;

	if (!supplier || !sram)
		return -EINVAL;
	*sram = NULL;
	mutex_lock(&f3rp70_sram_registry_lock);
	if (f3rp70_sram_registered && f3rp70_sram_registered->dev == supplier) {
		if (try_module_get(THIS_MODULE)) {
			*sram = f3rp70_sram_registered;
			kref_get(&(*sram)->ref);
			ret = 0;
		} else {
			ret = -ENODEV;
		}
	}
	mutex_unlock(&f3rp70_sram_registry_lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_sram_get);

int f3rp70_sram_get_active(struct f3rp70_sram **sram)
{
	int ret = -ENODEV;

	if (!sram)
		return -EINVAL;
	*sram = NULL;
	mutex_lock(&f3rp70_sram_registry_lock);
	if (f3rp70_sram_registered) {
		if (try_module_get(THIS_MODULE)) {
			*sram = f3rp70_sram_registered;
			kref_get(&(*sram)->ref);
			ret = 0;
		}
	}
	mutex_unlock(&f3rp70_sram_registry_lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_sram_get_active);

void f3rp70_sram_put(struct f3rp70_sram *sram)
{
	if (!sram)
		return;
	kref_put(&sram->ref, f3rp70_sram_release);
	module_put(THIS_MODULE);
}
EXPORT_SYMBOL_GPL(f3rp70_sram_put);

void __f3rp70_sram_put_internal(struct f3rp70_sram *sram)
{
	if (sram)
		kref_put(&sram->ref, f3rp70_sram_release);
}

int f3rp70_sram_user_read(struct f3rp70_sram *sram, size_t offset,
			  void *buffer, size_t length)
{
	size_t retlen = 0;
	int ret;

	if (!sram || (length && !buffer))
		return -EINVAL;
	if (offset > F3RP70_SRAM_USER_SIZE ||
	    length > F3RP70_SRAM_USER_SIZE - offset)
		return -EINVAL;

	mutex_lock(&sram->lock);
	if (!sram->live)
		ret = -ENODEV;
	else
		ret = f3rp70_sram_user_area_read(&sram->user_area_io,
						 (s64)offset, length, &retlen,
						 buffer);
	mutex_unlock(&sram->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_sram_user_read);

int f3rp70_sram_user_write(struct f3rp70_sram *sram, size_t offset,
			   const void *buffer, size_t length)
{
	size_t retlen = 0;
	int ret;

	if (!sram || (length && !buffer))
		return -EINVAL;
	if (offset > F3RP70_SRAM_USER_SIZE ||
	    length > F3RP70_SRAM_USER_SIZE - offset)
		return -EINVAL;

	mutex_lock(&sram->lock);
	if (!sram->live)
		ret = -ENODEV;
	else
		ret = f3rp70_sram_user_area_write(&sram->user_area_io,
						  (s64)offset, length, &retlen,
						  buffer);
	mutex_unlock(&sram->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_sram_user_write);

int f3rp70_sram_read_all(struct f3rp70_sram *sram, size_t offset,
			 void *buffer, size_t length)
{
	int ret = 0;

	if (!sram || (length && !buffer))
		return -EINVAL;
	if (offset > F3RP70_SRAM_TOTAL_SIZE ||
	    length > F3RP70_SRAM_TOTAL_SIZE - offset)
		return -EINVAL;

	mutex_lock(&sram->lock);
	if (!sram->live)
		ret = -ENODEV;
	else if (length)
		memcpy_fromio(buffer, (u8 __iomem *)sram->sram_base + offset,
			      length);
	mutex_unlock(&sram->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_sram_read_all);

int f3rp70_sram_write_restore(struct f3rp70_sram *sram, size_t offset,
			      const void *buffer, size_t length)
{
	int ret = 0;

	if (!sram || (length && !buffer))
		return -EINVAL;
	if (offset > F3RP70_SRAM_RESTORE_SIZE ||
	    length > F3RP70_SRAM_RESTORE_SIZE - offset)
		return -EINVAL;

	mutex_lock(&sram->lock);
	if (!sram->live)
		ret = -ENODEV;
	else if (length)
		memcpy_toio((u8 __iomem *)sram->sram_base + offset, buffer,
			    length);
	mutex_unlock(&sram->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_sram_write_restore);

int __f3rp70_sram_publish(struct f3rp70_sram *sram)
{
	mutex_lock(&f3rp70_sram_registry_lock);
	if (f3rp70_sram_registered) {
		mutex_unlock(&f3rp70_sram_registry_lock);
		return -EBUSY;
	}
	mutex_lock(&sram->lock);
	sram->live = true;
	mutex_unlock(&sram->lock);
	f3rp70_sram_registered = sram;
	mutex_unlock(&f3rp70_sram_registry_lock);
	return 0;
}

void __f3rp70_sram_unpublish(struct f3rp70_sram *sram)
{
	mutex_lock(&f3rp70_sram_registry_lock);
	if (f3rp70_sram_registered == sram)
		f3rp70_sram_registered = NULL;
	mutex_lock(&sram->lock);
	WRITE_ONCE(sram->accepting_mtd, false);
	sram->live = false;
	mutex_unlock(&sram->lock);
	mutex_unlock(&f3rp70_sram_registry_lock);
}
