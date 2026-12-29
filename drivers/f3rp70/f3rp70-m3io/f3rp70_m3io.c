// SPDX-License-Identifier: GPL-2.0-only
/* Copyright (C) 2026 Tombo Works */

#include <linux/errno.h>
#include <linux/export.h>
#include <linux/kref.h>
#include <linux/module.h>
#include <linux/mutex.h>

#include "f3rp70_m3io_internal.h"

/* Lock order: f3rp70_m3io_registry_lock -> io->lock -> bus->lock. */
static DEFINE_MUTEX(f3rp70_m3io_registry_lock);
static struct f3rp70_m3io *f3rp70_m3io_registered;

int __f3rp70_m3io_publish(struct f3rp70_m3io *io)
{
	int ret = 0;

	mutex_lock(&f3rp70_m3io_registry_lock);
	if (f3rp70_m3io_registered) {
		ret = -EBUSY;
	} else {
		mutex_lock(&io->lock);
		io->removing = false;
		mutex_unlock(&io->lock);
		f3rp70_m3io_registered = io;
	}
	mutex_unlock(&f3rp70_m3io_registry_lock);
	return ret;
}

void __f3rp70_m3io_unpublish(struct f3rp70_m3io *io)
{
	mutex_lock(&f3rp70_m3io_registry_lock);
	if (f3rp70_m3io_registered == io)
		f3rp70_m3io_registered = NULL;
	mutex_lock(&io->lock);
	/*
	 * Mask the level-high I/O IRQ in the same critical section as
	 * removing = true so the threaded ISR cannot return IRQ_NONE on an
	 * unmasked GIC line during remove().
	 */
	io->removing = true;
	__f3rp70_m3io_irq_mask_line_locked(io);
	mutex_unlock(&io->lock);
	mutex_unlock(&f3rp70_m3io_registry_lock);
}

int f3rp70_m3io_get_active(struct f3rp70_m3io **io)
{
	struct f3rp70_m3io *inst;

	if (!io)
		return -EINVAL;
	*io = NULL;

	mutex_lock(&f3rp70_m3io_registry_lock);
	inst = f3rp70_m3io_registered;
	if (!inst || !try_module_get(THIS_MODULE)) {
		mutex_unlock(&f3rp70_m3io_registry_lock);
		return -ENODEV;
	}
	kref_get(&inst->ref);
	mutex_unlock(&f3rp70_m3io_registry_lock);

	*io = inst;
	return 0;
}
EXPORT_SYMBOL_GPL(f3rp70_m3io_get_active);

void f3rp70_m3io_put(struct f3rp70_m3io *io)
{
	if (!io)
		return;
	kref_put(&io->ref, __f3rp70_m3io_driver_free);
	module_put(THIS_MODULE);
}
EXPORT_SYMBOL_GPL(f3rp70_m3io_put);

int f3rp70_m3io_read_input_words(struct f3rp70_m3io *io,
				 unsigned int unit, unsigned int slot,
				 unsigned int first_word, unsigned int words,
				 u16 *out)
{
	int ret;

	if (!io || !out)
		return -EINVAL;
	mutex_lock(&io->lock);
	ret = io->removing ? -ENODEV :
	      __f3rp70_m3io_access_read_input(io, unit, slot, first_word,
					      words, words, false, out);
	mutex_unlock(&io->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_m3io_read_input_words);

int f3rp70_m3io_read_output_words(struct f3rp70_m3io *io,
				  unsigned int unit, unsigned int slot,
				  unsigned int first_word, unsigned int words,
				  u16 *out)
{
	int ret;

	if (!io || !out)
		return -EINVAL;
	mutex_lock(&io->lock);
	ret = io->removing ? -ENODEV :
	      __f3rp70_m3io_access_read_output(io, unit, slot, first_word,
					       words, words, false, out);
	mutex_unlock(&io->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_m3io_read_output_words);

int f3rp70_m3io_write_output_words(struct f3rp70_m3io *io,
				   unsigned int unit, unsigned int slot,
				   unsigned int first_word, unsigned int words,
				   const u16 *data, const u16 *mask)
{
	int ret;

	if (!io || !data || !mask)
		return -EINVAL;
	mutex_lock(&io->lock);
	ret = io->removing ? -ENODEV :
	      __f3rp70_m3io_access_write_output(io, unit, slot, first_word,
						words, words, false, data, mask);
	mutex_unlock(&io->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_m3io_write_output_words);

int f3rp70_m3io_read_register(struct f3rp70_m3io *io,
			      unsigned int unit, unsigned int slot,
			      unsigned int width, unsigned int first,
			      unsigned int count, void *buf)
{
	int ret;

	if (!io || !buf)
		return -EINVAL;
	mutex_lock(&io->lock);
	ret = io->removing ? -ENODEV :
	      __f3rp70_m3io_access_read_register(io, unit, slot, width,
						 first, count, buf);
	mutex_unlock(&io->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_m3io_read_register);

int f3rp70_m3io_write_register(struct f3rp70_m3io *io,
			       unsigned int unit, unsigned int slot,
			       unsigned int width, unsigned int first,
			       unsigned int count, const void *buf)
{
	int ret;

	if (!io || !buf)
		return -EINVAL;
	mutex_lock(&io->lock);
	ret = io->removing ? -ENODEV :
	      __f3rp70_m3io_access_write_register(io, unit, slot, width,
						  first, count, buf);
	mutex_unlock(&io->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(f3rp70_m3io_write_register);
