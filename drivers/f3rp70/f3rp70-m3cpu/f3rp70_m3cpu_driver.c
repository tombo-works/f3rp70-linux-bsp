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

#include "f3rp70_m3cpu_internal.h"

void __f3rp70_m3cpu_driver_free(struct kref *ref)
{
	struct f3rp70_m3cpu *cpu = container_of(ref, struct f3rp70_m3cpu, ref);
	unsigned int i;

	/*
	 * Release Level 1 handles on final kref drop so open FDs waking during
	 * unbind never dereference freed bus/syshw instances.
	 */
	if (cpu->syshw) {
		f3rp70_syshw_put(cpu->syshw);
		cpu->syshw = NULL;
	}
	if (cpu->bus) {
		f3rp70_bus_put(cpu->bus);
		cpu->bus = NULL;
	}
	put_device(cpu->dev);
	for (i = 0; i < F3RP70_M3CPU_SLOTS; i++)
		mutex_destroy(&cpu->cmd_lock[i]);
	mutex_destroy(&cpu->lock);
	kfree(cpu);
}

static int f3rp70_m3cpu_driver_acquire_syshw(struct device *dev,
					     struct f3rp70_m3cpu *cpu)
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

	ret = f3rp70_syshw_get(&syshw_pdev->dev, &cpu->syshw);
	if (ret) {
		put_device(&syshw_pdev->dev);
		return ret;
	}

	link = device_link_add(dev, &syshw_pdev->dev, DL_FLAG_AUTOREMOVE_CONSUMER);
	put_device(&syshw_pdev->dev);
	if (!link) {
		f3rp70_syshw_put(cpu->syshw);
		cpu->syshw = NULL;
		return -ENOMEM;
	}
	return 0;
}

static int f3rp70_m3cpu_driver_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct f3rp70_m3cpu *cpu;
	unsigned int i;
	int ret;

	if (!dev->parent)
		return dev_err_probe(dev, -EINVAL, "bus parent missing\n");

	cpu = kzalloc(sizeof(*cpu), GFP_KERNEL);
	if (!cpu)
		return -ENOMEM;

	cpu->dev = get_device(dev);
	kref_init(&cpu->ref);
	mutex_init(&cpu->lock);
	INIT_WORK(&cpu->subunit_sync_work,
		  __f3rp70_m3cpu_event_subunit_sync_work);
	cpu->iot_nb.notifier_call = __f3rp70_m3cpu_event_iot_notify;
	cpu->irq = -1;
	for (i = 0; i < F3RP70_M3CPU_SLOTS; i++) {
		mutex_init(&cpu->cmd_lock[i]);
		init_waitqueue_head(&cpu->cmd_wq[i]);
		atomic_set(&cpu->cmd_seq[i], 0);
		cpu->qid[i] = -1;
	}

	ret = f3rp70_bus_get(dev->parent, &cpu->bus);
	if (ret)
		goto err_put_ctx;

	ret = f3rp70_m3cpu_driver_acquire_syshw(dev, cpu);
	if (ret)
		goto err_put_ctx;

	ret = platform_get_irq_optional(pdev, 0);
	if (ret < 0 && ret != -ENXIO)
		goto err_put_ctx;
	if (ret >= 0) {
		cpu->irq = ret;
		ret = request_threaded_irq(cpu->irq, NULL,
					   __f3rp70_m3cpu_event_irq_thread,
					   IRQF_ONESHOT | IRQF_NO_AUTOEN,
					   "f3rp70-m3cpu", cpu);
		if (ret) {
			cpu->irq = -1;
			goto err_put_ctx;
		}
	}

	/*
	 * Claim the singleton slot before enabling HW side effects (progrun,
	 * IOT notifier, SPI 31, /dev/m3cpu) so a duplicate probe fails cleanly
	 * without touching the active instance's CMI progrun or IRQ state.
	 */
	ret = __f3rp70_m3cpu_publish(cpu);
	if (ret)
		goto err_free_irq;

	cpu->misc = (struct miscdevice) {
		.minor = MISC_DYNAMIC_MINOR,
		.name = "m3cpu",
		.fops = &__f3rp70_m3cpu_chrdev_fops,
		.parent = dev,
		.mode = 0666,
	};

	ret = f3rp70_bus_cpu_set_progrun(cpu->bus, true);
	if (ret)
		dev_warn(dev, "failed to set CMI progrun: %d\n", ret);

	ret = f3rp70_bus_register_iot_notifier(cpu->bus, &cpu->iot_nb);
	if (ret)
		dev_warn(dev, "failed to register IOT notifier: %d\n", ret);
	else
		cpu->iot_nb_registered = true;

	/* Keep SPI 31 unmasked during normal operation to drain DCA rings. */
	if (cpu->irq >= 0) {
		mutex_lock(&cpu->lock);
		cpu->irq_enabled = true;
		enable_irq(cpu->irq);
		mutex_unlock(&cpu->lock);
	}

	ret = misc_register(&cpu->misc);
	if (ret)
		goto err_stop_event;

	platform_set_drvdata(pdev, cpu);
	dev_info(dev, "ready; minor=%d irq=%d\n", cpu->misc.minor, cpu->irq);
	return 0;

err_stop_event:
	__f3rp70_m3cpu_unpublish(cpu);
	f3rp70_bus_cpu_set_progrun(cpu->bus, false);
	__f3rp70_m3cpu_event_stop(cpu);
err_free_irq:
	if (cpu->irq >= 0)
		free_irq(cpu->irq, cpu);
err_put_ctx:
	kref_put(&cpu->ref, __f3rp70_m3cpu_driver_free);
	return dev_err_probe(dev, ret, "m3cpu probe failed\n");
}

static void f3rp70_m3cpu_driver_remove(struct platform_device *pdev)
{
	struct f3rp70_m3cpu *cpu = platform_get_drvdata(pdev);

	__f3rp70_m3cpu_unpublish(cpu);
	misc_deregister(&cpu->misc);
	f3rp70_bus_cpu_set_progrun(cpu->bus, false);
	__f3rp70_m3cpu_event_stop(cpu);
	if (cpu->irq >= 0)
		free_irq(cpu->irq, cpu);
	platform_set_drvdata(pdev, NULL);
	dev_info(&pdev->dev, "removed\n");
	kref_put(&cpu->ref, __f3rp70_m3cpu_driver_free);
}

static struct platform_driver f3rp70_m3cpu_driver = {
	.probe = f3rp70_m3cpu_driver_probe,
	.remove = f3rp70_m3cpu_driver_remove,
	.driver = {
		.name = "f3rp70-m3cpu",
	},
};
module_platform_driver(f3rp70_m3cpu_driver);

MODULE_DESCRIPTION("F3RP70 M3 CPU information and notification driver");
MODULE_AUTHOR("Tombo Works");
MODULE_LICENSE("GPL");
