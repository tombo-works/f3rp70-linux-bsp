// SPDX-License-Identifier: GPL-2.0-only
/* Copyright (C) 2026 Tombo Works */

#include <linux/device.h>
#include <linux/errno.h>
#include <linux/interrupt.h>
#include <linux/kref.h>
#include <linux/miscdevice.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/of_platform.h>
#include <linux/platform_device.h>
#include <linux/slab.h>

#include "f3rp70_m3io_internal.h"

void __f3rp70_m3io_driver_free(struct kref *ref)
{
	struct f3rp70_m3io *io = container_of(ref, struct f3rp70_m3io, ref);

	/* Release Level 1 handles only after all FDs and Level 3 refs drop. */
	if (io->syshw) {
		f3rp70_syshw_put(io->syshw);
		io->syshw = NULL;
	}
	if (io->bus) {
		f3rp70_bus_put(io->bus);
		io->bus = NULL;
	}
	put_device(io->dev);
	mutex_destroy(&io->lock);
	kfree(io);
}

static int f3rp70_m3io_driver_acquire_syshw(struct device *dev,
					    struct f3rp70_m3io *io)
{
	struct device_node *syshw_node;
	struct platform_device *syshw_pdev;
	struct device_link *link;
	int ret;

	if (!dev->parent || !dev->parent->of_node)
		return 0;

	syshw_node = of_parse_phandle(dev->parent->of_node, "ykgw,syshw", 0);
	if (!syshw_node)
		return 0;

	syshw_pdev = of_find_device_by_node(syshw_node);
	of_node_put(syshw_node);
	if (!syshw_pdev)
		return -EPROBE_DEFER;

	/*
	 * Acquire f3rp70-syshw before device_link_add() so built-in (=y) boot
	 * returns -EPROBE_DEFER cleanly when syshw has not probed yet.
	 */
	ret = f3rp70_syshw_get(&syshw_pdev->dev, &io->syshw);
	if (ret) {
		put_device(&syshw_pdev->dev);
		return ret;
	}

	link = device_link_add(dev, &syshw_pdev->dev,
			       DL_FLAG_AUTOREMOVE_CONSUMER);
	put_device(&syshw_pdev->dev);
	if (!link) {
		f3rp70_syshw_put(io->syshw);
		io->syshw = NULL;
		return -ENOMEM;
	}
	return 0;
}

static void f3rp70_m3io_driver_detect_extr(struct f3rp70_m3io *io)
{
	struct f3rp70_bus_system sys;
	struct f3rp70_bus_module_info mod;
	unsigned int slot;

	io->has_extr = false;
	io->monitor_extr = false;
	for (slot = 1U; slot <= F3RP70_BUS_SLOTS; slot++) {
		if (f3rp70_bus_read_modules(io->bus, 0U, slot, 1U, &mod))
			return;
		if (mod.type == F3RP70_BUS_MOD_TYPE_EXTR) {
			io->has_extr = true;
			break;
		}
	}
	if (io->has_extr && !f3rp70_bus_get_system(io->bus, &sys) &&
	    sys.self_slot == F3RP70_BUS_PRIMARY_CPUNO)
		io->monitor_extr = true;
}

static int f3rp70_m3io_driver_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct f3rp70_m3io *io;
	unsigned int i;
	int ret;

	if (!dev->parent)
		return dev_err_probe(dev, -EINVAL, "bus parent missing\n");

	io = kzalloc(sizeof(*io), GFP_KERNEL);
	if (!io)
		return -ENOMEM;

	io->dev = get_device(dev);
	kref_init(&io->ref);
	mutex_init(&io->lock);
	INIT_WORK(&io->subunit_work, __f3rp70_m3io_irq_subunit_work);
	atomic_set(&io->pending_subunit_mask, 0);
	io->irq = -1;
	for (i = 0; i < F3RP70_BUS_MOD_COUNT; i++)
		io->slots[i].qid = -1;

	ret = f3rp70_bus_get(dev->parent, &io->bus);
	if (ret)
		goto err_put_ctx;

	f3rp70_m3io_driver_detect_extr(io);

	ret = f3rp70_m3io_driver_acquire_syshw(dev, io);
	if (ret)
		goto err_put_bus;

	ret = platform_get_irq_optional(pdev, 0);
	if (ret < 0 && ret != -ENXIO)
		goto err_put_bus;
	if (ret >= 0) {
		io->irq = ret;
		ret = request_threaded_irq(io->irq, NULL,
					   __f3rp70_m3io_irq_thread,
					   IRQF_ONESHOT | IRQF_NO_AUTOEN,
					   "f3rp70-m3io", io);
		if (ret) {
			io->irq = -1;
			goto err_put_bus;
		}
		/*
		 * Keep the shared I/O IRQ unmasked on primary CPUs with a
		 * parent LR module so hot-added extension units are detected
		 * even before user space registers any I/O notify slot.
		 */
		if (io->monitor_extr) {
			mutex_lock(&io->lock);
			io->irq_enabled = true;
			enable_irq(io->irq);
			mutex_unlock(&io->lock);
		}
	}

	platform_set_drvdata(pdev, io);
	io->misc = (struct miscdevice) {
		.minor = MISC_DYNAMIC_MINOR,
		.name = "m3io",
		.fops = &__f3rp70_m3io_chrdev_fops,
		.parent = dev,
		.mode = 0666,
	};

	ret = __f3rp70_m3io_publish(io);
	if (ret)
		goto err_free_irq;

	/* Register /dev/m3io last so probe failure never races with open FDs. */
	ret = misc_register(&io->misc);
	if (ret)
		goto err_unpublish;

	dev_info(dev, "ready; minor=%d irq=%d\n", io->misc.minor, io->irq);
	return 0;

err_unpublish:
	__f3rp70_m3io_unpublish(io);
err_free_irq:
	__f3rp70_m3io_irq_stop(io);
	platform_set_drvdata(pdev, NULL);
	if (io->irq >= 0)
		free_irq(io->irq, io);
err_put_bus:
err_put_ctx:
	kref_put(&io->ref, __f3rp70_m3io_driver_free);
	return dev_err_probe(dev, ret, "m3io probe failed\n");
}

static void f3rp70_m3io_driver_remove(struct platform_device *pdev)
{
	struct f3rp70_m3io *io = platform_get_drvdata(pdev);

	__f3rp70_m3io_unpublish(io);
	misc_deregister(&io->misc);
	__f3rp70_m3io_irq_stop(io);
	if (io->irq >= 0)
		free_irq(io->irq, io);
	platform_set_drvdata(pdev, NULL);
	dev_info(&pdev->dev, "removed\n");
	kref_put(&io->ref, __f3rp70_m3io_driver_free);
}

static struct platform_driver f3rp70_m3io_driver = {
	.probe = f3rp70_m3io_driver_probe,
	.remove = f3rp70_m3io_driver_remove,
	.driver = {
		.name = "f3rp70-m3io",
	},
};
module_platform_driver(f3rp70_m3io_driver);

MODULE_DESCRIPTION("F3RP70 M3 I/O information, access, and notification driver");
MODULE_AUTHOR("Tombo Works");
MODULE_LICENSE("GPL");
