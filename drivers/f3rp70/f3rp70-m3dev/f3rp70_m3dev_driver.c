// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2014-2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

#include <linux/device.h>
#include <linux/errno.h>
#include <linux/lockdep.h>
#include <linux/mm.h>
#include <linux/module.h>
#include <linux/slab.h>
#include <linux/string.h>

#include "f3rp70_m3dev_internal.h"

/* 4.14 m3dev_init() default shared device layout before SET_COM_CONFIG. */
static const struct m3dev_com_config f3rp70_m3dev_driver_default_com = {
	.com = {
		.relay_count = { F3RP70_M3DEV_COM_MAX_RELAYS, 0, 0, 0 },
		.register_count = { F3RP70_M3DEV_COM_MAX_REGS, 0, 0, 0 },
	},
	.ext_com = {
		.relay_count = { F3RP70_M3DEV_EXCOM_MAX_RELAYS, 0, 0, 0 },
		.register_count = { F3RP70_M3DEV_EXCOM_MAX_REGS, 0, 0, 0 },
	},
};

/* 4.14 m3dev_init() default link device layout before SET_LINK_CONFIG. */
static const struct m3dev_link_config f3rp70_m3dev_driver_default_link = {
	.relay_count = {
		F3RP70_M3DEV_LINK_MAX_RELAYS,
		F3RP70_M3DEV_LINK_MAX_RELAYS,
		0, 0, 0, 0, 0, 0,
	},
	.register_count = {
		F3RP70_M3DEV_LINK_MAX_REGS,
		F3RP70_M3DEV_LINK_MAX_REGS,
		0, 0, 0, 0, 0, 0,
	},
};

static struct f3rp70_m3dev *f3rp70_m3dev_driver_instance;

void __f3rp70_m3dev_driver_free(struct kref *ref)
{
	struct f3rp70_m3dev *dev = container_of(ref, struct f3rp70_m3dev, ref);

	mutex_destroy(&dev->lock);
	kfree(dev);
}

/*
 * Symmetric with f3rp70_m3dev_driver_ensure_bus(): if a cached SRAM handle
 * goes stale (-ENODEV after unbind/rebind), drop it and attempt one lazy
 * re-acquisition from the active f3rp70-sram instance.
 */
static int f3rp70_m3dev_driver_sram_xfer(struct f3rp70_m3dev *dev,
					 size_t offset, u8 *rd_buf,
					 const u8 *wr_buf, size_t len)
{
	int ret;

	lockdep_assert_held(&dev->lock);
	if (!dev->sram) {
		ret = f3rp70_sram_get_active(&dev->sram);
		if (ret)
			return -ENODEV;
	}

	ret = wr_buf ? f3rp70_sram_user_write(dev->sram, offset, wr_buf, len) :
		       f3rp70_sram_user_read(dev->sram, offset, rd_buf, len);
	if (ret != -ENODEV)
		return ret;

	f3rp70_sram_put(dev->sram);
	dev->sram = NULL;
	ret = f3rp70_sram_get_active(&dev->sram);
	if (ret)
		return -ENODEV;

	ret = wr_buf ? f3rp70_sram_user_write(dev->sram, offset, wr_buf, len) :
		       f3rp70_sram_user_read(dev->sram, offset, rd_buf, len);
	if (ret == -ENODEV) {
		f3rp70_sram_put(dev->sram);
		dev->sram = NULL;
	}
	return ret;
}

static int f3rp70_m3dev_driver_read_relay(void *context, size_t offset,
					  u8 *buf, size_t len)
{
	struct f3rp70_m3dev *dev = context;

	if (dev->layout.location == F3RP70_M3DEV_LOC_SRAM)
		return f3rp70_m3dev_driver_sram_xfer(dev, offset, buf, NULL,
						     len);
	memcpy(buf, dev->ram_relay + offset, len);
	return 0;
}

static int f3rp70_m3dev_driver_write_relay(void *context, size_t offset,
					   const u8 *buf, size_t len)
{
	struct f3rp70_m3dev *dev = context;

	if (dev->layout.location == F3RP70_M3DEV_LOC_SRAM)
		return f3rp70_m3dev_driver_sram_xfer(dev, offset, NULL, buf,
						     len);
	memcpy(dev->ram_relay + offset, buf, len);
	return 0;
}

static int f3rp70_m3dev_driver_read_reg(void *context, size_t offset,
					u8 *buf, size_t len)
{
	struct f3rp70_m3dev *dev = context;

	if (dev->layout.location == F3RP70_M3DEV_LOC_SRAM)
		return f3rp70_m3dev_driver_sram_xfer(dev,
						     dev->layout.relay_bytes +
						     offset, buf, NULL, len);
	memcpy(buf, dev->ram_reg + offset, len);
	return 0;
}

static int f3rp70_m3dev_driver_write_reg(void *context, size_t offset,
					 const u8 *buf, size_t len)
{
	struct f3rp70_m3dev *dev = context;

	if (dev->layout.location == F3RP70_M3DEV_LOC_SRAM)
		return f3rp70_m3dev_driver_sram_xfer(dev,
						     dev->layout.relay_bytes +
						     offset, NULL, buf, len);
	memcpy(dev->ram_reg + offset, buf, len);
	return 0;
}

static int f3rp70_m3dev_driver_ensure_bus(struct f3rp70_m3dev *dev,
					  struct f3rp70_bus_system *sys)
{
	int ret;

	lockdep_assert_held(&dev->lock);
	if (dev->bus) {
		ret = f3rp70_bus_get_system(dev->bus, sys);
		if (!ret)
			return 0;
		f3rp70_bus_put(dev->bus);
		dev->bus = NULL;
	}
	ret = f3rp70_bus_get_active(&dev->bus);
	if (ret)
		return -ENODEV;
	ret = f3rp70_bus_get_system(dev->bus, sys);
	if (ret) {
		f3rp70_bus_put(dev->bus);
		dev->bus = NULL;
		return -ENODEV;
	}
	return 0;
}

static int f3rp70_m3dev_driver_prepare_shared(struct f3rp70_m3dev *dev,
					      unsigned int slot)
{
	struct f3rp70_bus_system sys;
	int ret;

	ret = f3rp70_m3dev_driver_ensure_bus(dev, &sys);
	if (ret)
		return ret;
	if (slot < 1 || slot > F3RP70_BUS_CPU_SLOTS)
		return -EINVAL;
	if (slot != sys.self_slot && !sys.cpuad[slot - 1])
		return -ENXIO;
	return 0;
}

static int f3rp70_m3dev_driver_shared_read16(void *context, unsigned int slot,
					     unsigned int word_offset,
					     u16 *buf, unsigned int words)
{
	struct f3rp70_m3dev *dev = context;
	int ret;

	ret = f3rp70_m3dev_driver_prepare_shared(dev, slot);
	if (ret)
		return ret;
	return f3rp70_bus_cpu_cra_read16(dev->bus, slot, word_offset,
					 buf, words);
}

static int f3rp70_m3dev_driver_shared_write16(void *context, unsigned int slot,
					      unsigned int word_offset,
					      const u16 *buf,
					      unsigned int words)
{
	struct f3rp70_m3dev *dev = context;
	int ret;

	ret = f3rp70_m3dev_driver_prepare_shared(dev, slot);
	if (ret)
		return ret;
	return f3rp70_bus_cpu_cra_write16(dev->bus, slot, word_offset,
					  buf, words);
}

static void f3rp70_m3dev_driver_init_io(struct f3rp70_m3dev *dev)
{
	dev->io.context = dev;
	dev->io.read_relay = f3rp70_m3dev_driver_read_relay;
	dev->io.write_relay = f3rp70_m3dev_driver_write_relay;
	dev->io.read_reg = f3rp70_m3dev_driver_read_reg;
	dev->io.write_reg = f3rp70_m3dev_driver_write_reg;
	dev->shared_io.context = dev;
	dev->shared_io.read16 = f3rp70_m3dev_driver_shared_read16;
	dev->shared_io.write16 = f3rp70_m3dev_driver_shared_write16;
}

static void f3rp70_m3dev_driver_release_storage(struct f3rp70_m3dev *dev)
{
	lockdep_assert_held(&dev->lock);
	kvfree(dev->ram_relay);
	kvfree(dev->ram_reg);
	kvfree(dev->link_relay);
	kvfree(dev->link_reg);
	dev->ram_relay = NULL;
	dev->ram_reg = NULL;
	dev->link_relay = NULL;
	dev->link_reg = NULL;
	if (dev->sram) {
		f3rp70_sram_put(dev->sram);
		dev->sram = NULL;
	}
	if (dev->bus) {
		f3rp70_bus_put(dev->bus);
		dev->bus = NULL;
	}
	memset(&dev->layout, 0, sizeof(dev->layout));
	memset(&dev->shared_layout, 0, sizeof(dev->shared_layout));
	memset(&dev->link_layout, 0, sizeof(dev->link_layout));
}

static int f3rp70_m3dev_driver_apply_config(struct f3rp70_m3dev *dev,
					    u32 location, u32 relay_bits,
					    u32 register_words,
					    bool require_live)
{
	struct f3rp70_m3dev_table_layout next;
	u8 *new_relay = NULL;
	u8 *new_reg = NULL;
	struct f3rp70_sram *new_sram = NULL;
	u8 *old_relay;
	u8 *old_reg;
	struct f3rp70_sram *old_sram;
	int ret;

	ret = f3rp70_m3dev_table_validate_config(location, relay_bits,
						 register_words, &next);
	if (ret)
		return ret;

	if (location == F3RP70_M3DEV_LOC_RAM) {
		if (next.relay_bytes) {
			new_relay = kvzalloc(next.relay_bytes, GFP_KERNEL);
			if (!new_relay)
				return -ENOMEM;
		}
		if (next.register_bytes) {
			new_reg = kvzalloc(next.register_bytes, GFP_KERNEL);
			if (!new_reg) {
				kvfree(new_relay);
				return -ENOMEM;
			}
		}
	} else {
		ret = f3rp70_sram_get_active(&new_sram);
		if (ret)
			return -F3RP70_M3DEV_ERR_NO_DEVICE;
	}

	mutex_lock(&dev->lock);
	if (require_live && !dev->live) {
		mutex_unlock(&dev->lock);
		kvfree(new_relay);
		kvfree(new_reg);
		if (new_sram)
			f3rp70_sram_put(new_sram);
		return -ENODEV;
	}
	old_relay = dev->ram_relay;
	old_reg = dev->ram_reg;
	old_sram = dev->sram;

	dev->ram_relay = new_relay;
	dev->ram_reg = new_reg;
	dev->sram = new_sram;
	dev->layout = next;
	mutex_unlock(&dev->lock);

	kvfree(old_relay);
	kvfree(old_reg);
	if (old_sram)
		f3rp70_sram_put(old_sram);
	return 0;
}

int __f3rp70_m3dev_driver_set_config(struct f3rp70_m3dev *dev, u32 location,
				     u32 relay_bits, u32 register_words)
{
	return f3rp70_m3dev_driver_apply_config(dev, location, relay_bits,
						register_words, true);
}

int __f3rp70_m3dev_driver_get_config(struct f3rp70_m3dev *dev,
				     struct m3dev_intnl_get_config *out)
{
	int ret = 0;

	mutex_lock(&dev->lock);
	if (!dev->live) {
		ret = -ENODEV;
	} else {
		/* Never leak kernel pointers; libm3 refer only uses size fields. */
		out->relay_address = 0;
		out->relay_size = dev->layout.relay_bits;
		out->register_address = 0;
		out->register_size = dev->layout.register_words;
	}
	mutex_unlock(&dev->lock);
	return ret;
}

int __f3rp70_m3dev_driver_set_com_config(struct f3rp70_m3dev *dev,
					 const struct m3dev_com_config *cfg)
{
	struct f3rp70_m3dev_shared_layout next;
	int ret;

	ret = f3rp70_m3dev_shared_set_config(cfg, &next);
	if (ret)
		return ret;

	mutex_lock(&dev->lock);
	if (!dev->live)
		ret = -ENODEV;
	else
		dev->shared_layout = next;
	mutex_unlock(&dev->lock);
	return ret;
}

int __f3rp70_m3dev_driver_get_com_config(struct f3rp70_m3dev *dev,
					 struct m3dev_com_config *out)
{
	int ret = 0;

	mutex_lock(&dev->lock);
	if (!dev->live)
		ret = -ENODEV;
	else
		f3rp70_m3dev_shared_get_config(&dev->shared_layout, out);
	mutex_unlock(&dev->lock);
	return ret;
}

int __f3rp70_m3dev_driver_set_link_config(struct f3rp70_m3dev *dev,
					  const struct m3dev_link_config *cfg)
{
	struct f3rp70_m3dev_link_layout next;
	int ret;

	ret = f3rp70_m3dev_link_set_config(cfg, &next);
	if (ret)
		return ret;

	mutex_lock(&dev->lock);
	if (!dev->live)
		ret = -ENODEV;
	else
		dev->link_layout = next;
	mutex_unlock(&dev->lock);
	return ret;
}

int __f3rp70_m3dev_driver_get_link_config(struct f3rp70_m3dev *dev,
					  struct m3dev_link_config *out)
{
	int ret = 0;

	mutex_lock(&dev->lock);
	if (!dev->live)
		ret = -ENODEV;
	else
		f3rp70_m3dev_link_get_config(&dev->link_layout, out);
	mutex_unlock(&dev->lock);
	return ret;
}

int __f3rp70_m3dev_driver_max_num(struct f3rp70_m3dev *dev,
				  enum f3rp70_m3dev_limit_kind kind,
				  size_t *max_num)
{
	int ret = 0;

	switch (kind) {
	case F3RP70_M3DEV_LIMIT_COM_REL:
		*max_num = F3RP70_M3DEV_COM_MAX_RELAY_WORDS;
		return 0;
	case F3RP70_M3DEV_LIMIT_COM_REL_B:
		*max_num = F3RP70_M3DEV_COM_MAX_RELAYS;
		return 0;
	case F3RP70_M3DEV_LIMIT_COM_REG:
		*max_num = F3RP70_M3DEV_EXCOM_MAX_REGS;
		return 0;
	case F3RP70_M3DEV_LIMIT_LINK_REL:
		*max_num = F3RP70_M3DEV_LINK_MAX_RELAY_WORDS;
		return 0;
	case F3RP70_M3DEV_LIMIT_LINK_REL_B:
		*max_num = F3RP70_M3DEV_LINK_MAX_RELAYS;
		return 0;
	case F3RP70_M3DEV_LIMIT_LINK_REG:
		*max_num = F3RP70_M3DEV_LINK_MAX_REGS;
		return 0;
	default:
		break;
	}

	mutex_lock(&dev->lock);
	if (!dev->live)
		ret = -ENODEV;
	else if (kind == F3RP70_M3DEV_LIMIT_INTNL_REL)
		*max_num = dev->layout.relay_bits / F3RP70_M3DEV_WORD_BITS;
	else if (kind == F3RP70_M3DEV_LIMIT_INTNL_REL_B)
		*max_num = dev->layout.relay_bits;
	else
		*max_num = dev->layout.register_words;
	mutex_unlock(&dev->lock);
	return ret;
}

static int __init f3rp70_m3dev_driver_init(void)
{
	struct f3rp70_m3dev *dev;
	int ret;

	dev = kzalloc(sizeof(*dev), GFP_KERNEL);
	if (!dev)
		return -ENOMEM;

	kref_init(&dev->ref);
	mutex_init(&dev->lock);
	f3rp70_m3dev_driver_init_io(dev);

	ret = f3rp70_m3dev_driver_apply_config(dev, F3RP70_M3DEV_LOC_RAM,
					       F3RP70_M3DEV_DEFAULT_RELAYS,
					       F3RP70_M3DEV_DEFAULT_REGISTERS,
					       false);
	if (ret)
		goto err_free;

	ret = f3rp70_m3dev_shared_set_config(&f3rp70_m3dev_driver_default_com,
					     &dev->shared_layout);
	if (ret)
		goto err_release;

	dev->link_relay = kvzalloc(F3RP70_M3DEV_LINK_RELAY_BYTES, GFP_KERNEL);
	if (!dev->link_relay) {
		ret = -ENOMEM;
		goto err_release;
	}
	dev->link_reg = kvzalloc(F3RP70_M3DEV_LINK_REG_BYTES, GFP_KERNEL);
	if (!dev->link_reg) {
		ret = -ENOMEM;
		goto err_release;
	}
	ret = f3rp70_m3dev_link_set_config(&f3rp70_m3dev_driver_default_link,
					   &dev->link_layout);
	if (ret)
		goto err_release;

	ret = __f3rp70_m3dev_publish(dev);
	if (ret)
		goto err_release;

	/* Register /dev/m3dev last so init failure never races with open FDs. */
	dev->misc = (struct miscdevice) {
		.minor = MISC_DYNAMIC_MINOR,
		.name = "m3dev",
		.fops = &__f3rp70_m3dev_chrdev_fops,
		.mode = 0666,
	};
	ret = misc_register(&dev->misc);
	if (ret)
		goto err_unpublish;

	f3rp70_m3dev_driver_instance = dev;
	dev_info(dev->misc.this_device, "ready; minor=%d\n", dev->misc.minor);
	return 0;

err_unpublish:
	__f3rp70_m3dev_unpublish(dev);
err_release:
	mutex_lock(&dev->lock);
	f3rp70_m3dev_driver_release_storage(dev);
	mutex_unlock(&dev->lock);
err_free:
	kref_put(&dev->ref, __f3rp70_m3dev_driver_free);
	return ret;
}

static void __exit f3rp70_m3dev_driver_exit(void)
{
	struct f3rp70_m3dev *dev = f3rp70_m3dev_driver_instance;

	if (!dev)
		return;
	f3rp70_m3dev_driver_instance = NULL;
	__f3rp70_m3dev_unpublish(dev);
	misc_deregister(&dev->misc);
	mutex_lock(&dev->lock);
	f3rp70_m3dev_driver_release_storage(dev);
	mutex_unlock(&dev->lock);
	kref_put(&dev->ref, __f3rp70_m3dev_driver_free);
	pr_info("f3rp70-m3dev: removed\n");
}

#ifdef MODULE
module_init(f3rp70_m3dev_driver_init);
#else
/* Defer until Level 1 platform drivers finish binding, before Level 3. */
late_initcall(f3rp70_m3dev_driver_init);
#endif
module_exit(f3rp70_m3dev_driver_exit);

MODULE_DESCRIPTION("F3RP70 M3 internal RAM and SRAM device driver");
MODULE_AUTHOR("Tombo Works");
MODULE_LICENSE("GPL");
