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

#include "f3rp70_m3ras_internal.h"

void __f3rp70_m3ras_driver_free(struct kref *ref)
{
	struct f3rp70_m3ras *ras = container_of(ref, struct f3rp70_m3ras, ref);

	put_device(ras->dev);
	mutex_destroy(&ras->lock);
	kfree(ras);
}

static irqreturn_t f3rp70_m3ras_driver_irq_thread(int irq, void *context)
{
	struct f3rp70_m3ras *ras = context;
	irqreturn_t result = IRQ_NONE;
	int handled;

	mutex_lock(&ras->lock);
	if (!ras->stopping) {
		/*
		 * SPI 29 (fail) and SPI 54 (alarm) are IRQ_TYPE_LEVEL_HIGH:
		 * if HW mask writes fail (handled < 0), mask the GIC line
		 * immediately so an uncleared level line cannot storm and
		 * starve the PREEMPT_RT CPU.
		 */
		if (irq == ras->fail_irq) {
			handled = __f3rp70_m3ras_alarm_handle_fail(ras);
			if (handled < 0 && ras->fail_irq_enabled) {
				disable_irq_nosync(ras->fail_irq);
				ras->fail_irq_enabled = false;
			}
			result = handled ? IRQ_HANDLED : IRQ_NONE;
		} else {
			handled = __f3rp70_m3ras_alarm_handle_pl(ras);
			if (handled < 0 && ras->alarm_irq_enabled) {
				disable_irq_nosync(ras->alarm_irq);
				ras->alarm_irq_enabled = false;
			}
			result = handled ? IRQ_HANDLED : IRQ_NONE;
		}
	}
	mutex_unlock(&ras->lock);
	return result;
}

static int f3rp70_m3ras_driver_acquire_sram(struct device *dev,
					    struct f3rp70_m3ras *ras)
{
	struct device_node *sram_node;
	struct platform_device *sram_pdev;
	struct device_link *link;
	int ret;

	if (!dev->parent || !dev->parent->of_node)
		return 0;

	sram_node = of_parse_phandle(dev->parent->of_node, "ykgw,sram", 0);
	if (!sram_node)
		return 0;

	sram_pdev = of_find_device_by_node(sram_node);
	of_node_put(sram_node);
	if (!sram_pdev)
		return -EPROBE_DEFER;

	/*
	 * Acquire f3rp70-sram before adding the device_link so built-in (=y)
	 * boot cleanly returns -EPROBE_DEFER until f3rp70-sram has probed.
	 */
	ret = f3rp70_sram_get(&sram_pdev->dev, &ras->sram);
	if (ret) {
		put_device(&sram_pdev->dev);
		return ret;
	}

	link = device_link_add(dev, &sram_pdev->dev, DL_FLAG_AUTOREMOVE_CONSUMER);
	put_device(&sram_pdev->dev);
	if (!link) {
		f3rp70_sram_put(ras->sram);
		ras->sram = NULL;
		return -ENOMEM;
	}
	return 0;
}

static void f3rp70_m3ras_driver_stop(struct f3rp70_m3ras *ras)
{
	mutex_lock(&ras->lock);
	if (!ras->stopping)
		__f3rp70_m3ras_alarm_stop(ras);
	if (ras->fail_irq_enabled) {
		disable_irq_nosync(ras->fail_irq);
		ras->fail_irq_enabled = false;
	}
	if (ras->alarm_irq_enabled) {
		disable_irq_nosync(ras->alarm_irq);
		ras->alarm_irq_enabled = false;
	}
	mutex_unlock(&ras->lock);
	if (ras->fail_irq >= 0)
		synchronize_irq(ras->fail_irq);
	if (ras->alarm_irq >= 0)
		synchronize_irq(ras->alarm_irq);
}

static int f3rp70_m3ras_driver_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct f3rp70_m3ras *ras;
	int ret;

	if (!dev->parent)
		return dev_err_probe(dev, -EINVAL, "bus parent missing\n");

	ras = kzalloc(sizeof(*ras), GFP_KERNEL);
	if (!ras)
		return -ENOMEM;

	ras->dev = get_device(dev);
	kref_init(&ras->ref);
	mutex_init(&ras->lock);
	f3rp70_m3ras_lr_init(&ras->lr_state);
	ras->fail_irq = -1;
	ras->alarm_irq = -1;

	ret = f3rp70_bus_get(dev->parent, &ras->bus);
	if (ret)
		goto err_put_ctx;

	ret = f3rp70_m3ras_driver_acquire_sram(dev, ras);
	if (ret)
		goto err_put_bus;

	ret = __f3rp70_m3ras_alarm_init(ras);
	if (ret)
		goto err_put_sram;

	/*
	 * Use manual request_threaded_irq()/free_irq() rather than devm_*:
	 * devm teardown runs after remove() releases sram/bus handles, which
	 * would allow a late IRQ thread to dereference freed Level 1 handles.
	 */
	ret = platform_get_irq_byname_optional(pdev, "fail");
	if (ret < 0 && ret != -ENXIO)
		goto err_put_sram;
	if (ret >= 0) {
		ras->fail_irq = ret;
		ret = request_threaded_irq(ras->fail_irq, NULL,
					   f3rp70_m3ras_driver_irq_thread,
					   IRQF_ONESHOT | IRQF_NO_AUTOEN,
					   "f3rp70-m3ras-fail", ras);
		if (ret) {
			ras->fail_irq = -1;
			goto err_put_sram;
		}
	}

	ret = platform_get_irq_byname_optional(pdev, "alarm");
	if (ret < 0 && ret != -ENXIO)
		goto err_free_fail_irq;
	if (ret >= 0) {
		ras->alarm_irq = ret;
		ret = request_threaded_irq(ras->alarm_irq, NULL,
					   f3rp70_m3ras_driver_irq_thread,
					   IRQF_ONESHOT | IRQF_NO_AUTOEN,
					   "f3rp70-m3ras-alarm", ras);
		if (ret) {
			ras->alarm_irq = -1;
			goto err_free_fail_irq;
		}
	}

	platform_set_drvdata(pdev, ras);

	mutex_lock(&ras->lock);
	if (ras->fail_irq >= 0) {
		enable_irq(ras->fail_irq);
		ras->fail_irq_enabled = true;
	}
	if (ras->alarm_irq >= 0) {
		ret = __f3rp70_m3ras_alarm_enable_monitors(ras);
		if (ret)
			dev_warn(dev, "failed to arm PL alarm monitors: %d\n",
				 ret);
		enable_irq(ras->alarm_irq);
		ras->alarm_irq_enabled = true;
	}
	mutex_unlock(&ras->lock);

	ras->misc = (struct miscdevice) {
		.minor = MISC_DYNAMIC_MINOR,
		.name = "m3ras",
		.fops = &__f3rp70_m3ras_chrdev_fops,
		.parent = dev,
		.mode = 0666,
	};
	ret = misc_register(&ras->misc);
	if (ret)
		goto err_stop_irq;

	dev_info(dev, "ready; minor=%d fail_irq=%d alarm_irq=%d\n",
		 ras->misc.minor, ras->fail_irq, ras->alarm_irq);
	return 0;

err_stop_irq:
	f3rp70_m3ras_driver_stop(ras);
	platform_set_drvdata(pdev, NULL);
	if (ras->alarm_irq >= 0)
		free_irq(ras->alarm_irq, ras);
err_free_fail_irq:
	if (ras->fail_irq >= 0)
		free_irq(ras->fail_irq, ras);
err_put_sram:
	f3rp70_sram_put(ras->sram);
	ras->sram = NULL;
err_put_bus:
	f3rp70_bus_put(ras->bus);
	ras->bus = NULL;
err_put_ctx:
	kref_put(&ras->ref, __f3rp70_m3ras_driver_free);
	return dev_err_probe(dev, ret, "m3ras probe failed\n");
}

static void f3rp70_m3ras_driver_remove(struct platform_device *pdev)
{
	struct f3rp70_m3ras *ras = platform_get_drvdata(pdev);

	misc_deregister(&ras->misc);
	f3rp70_m3ras_driver_stop(ras);
	if (ras->alarm_irq >= 0)
		free_irq(ras->alarm_irq, ras);
	if (ras->fail_irq >= 0)
		free_irq(ras->fail_irq, ras);
	f3rp70_sram_put(ras->sram);
	ras->sram = NULL;
	f3rp70_bus_put(ras->bus);
	ras->bus = NULL;
	platform_set_drvdata(pdev, NULL);
	dev_info(&pdev->dev, "removed\n");
	kref_put(&ras->ref, __f3rp70_m3ras_driver_free);
}

static struct platform_driver f3rp70_m3ras_driver = {
	.probe = f3rp70_m3ras_driver_probe,
	.remove = f3rp70_m3ras_driver_remove,
	.driver = {
		.name = "f3rp70-m3ras",
	},
};
module_platform_driver(f3rp70_m3ras_driver);

MODULE_DESCRIPTION("F3RP70 M3 RAS failure and alarm notification driver");
MODULE_AUTHOR("Tombo Works");
MODULE_LICENSE("GPL");
