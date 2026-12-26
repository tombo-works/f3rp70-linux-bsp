// SPDX-License-Identifier: GPL-2.0-only
/* Copyright (C) 2026 Tombo Works */

#include <linux/device.h>
#include <linux/err.h>
#include <linux/io.h>
#include <linux/ioport.h>
#include <linux/kref.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/slab.h>

#include "f3rp70_bus_internal.h"

struct f3rp70_bus_region_desc {
	const char *dt_name;
	resource_size_t min_size;
};

static const struct f3rp70_bus_region_desc
f3rp70_bus_regions[F3RP70_BUS_REG_COUNT] = {
	[F3RP70_BUS_REG_BIC_LOW] = {
		"bic-low", F3RP70_BUS_BIC_LOW_SIZE,
	},
	[F3RP70_BUS_REG_BIC_HIGH] = {
		"bic-high", F3RP70_BUS_BIC_HIGH_SIZE,
	},
	[F3RP70_BUS_REG_COM] = {
		"com", F3RP70_BUS_COM_SIZE,
	},
	[F3RP70_BUS_REG_SYS] = {
		"sys", F3RP70_BUS_SYS_SIZE,
	},
	[F3RP70_BUS_REG_MOD] = {
		"mod", F3RP70_BUS_MOD_SIZE,
	},
	[F3RP70_BUS_REG_IRQ_TABLE] = {
		"irq-table", F3RP70_BUS_IRQ_TABLE_SIZE,
	},
	[F3RP70_BUS_REG_DMA_BUF] = {
		"dma-buf", F3RP70_BUS_DMA_BUF_SIZE,
	},
	[F3RP70_BUS_REG_FLC_BUF] = {
		"flc-buf", F3RP70_BUS_DMA_FLC_SIZE,
	},
	[F3RP70_BUS_REG_PL_ICR] = {
		"pl-icr", F3RP70_BUS_PL_ICR_MIN_SIZE,
	},
};

static u8 f3rp70_bus_driver_read8(void *context, enum f3rp70_bus_region region,
				  unsigned int offset)
{
	struct f3rp70_bus *bus = context;

	return readb(bus->base[region] + offset);
}

static u16 f3rp70_bus_driver_read16(void *context, enum f3rp70_bus_region region,
				    unsigned int offset)
{
	struct f3rp70_bus *bus = context;

	return readw(bus->base[region] + offset);
}

static u32 f3rp70_bus_driver_read32(void *context, enum f3rp70_bus_region region,
				    unsigned int offset)
{
	struct f3rp70_bus *bus = context;

	return readl(bus->base[region] + offset);
}

static void f3rp70_bus_driver_write8(void *context, enum f3rp70_bus_region region,
				     unsigned int offset, u8 value)
{
	struct f3rp70_bus *bus = context;

	writeb(value, bus->base[region] + offset);
}

static void f3rp70_bus_driver_write16(void *context, enum f3rp70_bus_region region,
				      unsigned int offset, u16 value)
{
	struct f3rp70_bus *bus = context;

	writew(value, bus->base[region] + offset);
}

static void f3rp70_bus_driver_write32(void *context, enum f3rp70_bus_region region,
				      unsigned int offset, u32 value)
{
	struct f3rp70_bus *bus = context;

	writel(value, bus->base[region] + offset);
}

static int f3rp70_bus_driver_map_regions(struct platform_device *pdev,
					 struct f3rp70_bus *bus)
{
	struct device *dev = &pdev->dev;
	unsigned int i;

	for (i = 0; i < F3RP70_BUS_REG_COUNT; i++) {
		const struct f3rp70_bus_region_desc *desc = &f3rp70_bus_regions[i];
		struct resource *res;

		res = platform_get_resource_byname(pdev, IORESOURCE_MEM,
						   desc->dt_name);
		if (!res)
			return dev_err_probe(dev, -EINVAL,
					     "missing DT region %s\n",
					     desc->dt_name);
		if (resource_size(res) < desc->min_size)
			return dev_err_probe(dev, -EINVAL,
					     "short DT region %s\n",
					     desc->dt_name);
		bus->base[i] = devm_ioremap_resource(dev, res);
		if (IS_ERR(bus->base[i]))
			return dev_err_probe(dev, PTR_ERR(bus->base[i]),
					     "cannot map %s\n", desc->dt_name);
	}
	bus->pl_icr_ready = true;
	return 0;
}

static void f3rp70_bus_driver_unregister_children(struct f3rp70_bus *bus)
{
	if (bus->wdt_child && !IS_ERR(bus->wdt_child)) {
		platform_device_unregister(bus->wdt_child);
		bus->wdt_child = NULL;
	}
	if (bus->ras_child && !IS_ERR(bus->ras_child)) {
		platform_device_unregister(bus->ras_child);
		bus->ras_child = NULL;
	}
	if (bus->cpu_child && !IS_ERR(bus->cpu_child)) {
		platform_device_unregister(bus->cpu_child);
		bus->cpu_child = NULL;
	}
	if (bus->io_child && !IS_ERR(bus->io_child)) {
		platform_device_unregister(bus->io_child);
		bus->io_child = NULL;
	}
}

static int f3rp70_bus_driver_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct resource io_irq = { 0 };
	struct resource cpu_irq = { 0 };
	struct resource ras_res[2] = { 0 };
	unsigned int ras_nres = 0;
	struct f3rp70_bus *bus;
	int irq, cmd_irq, fail_irq, alarm_irq, ret;

	irq = platform_get_irq(pdev, 0);
	if (irq < 0)
		return dev_err_probe(dev, irq, "bus IRQ missing\n");

	cmd_irq = platform_get_irq_optional(pdev, 1);
	if (cmd_irq < 0 && cmd_irq != -ENXIO)
		return dev_err_probe(dev, cmd_irq, "bus CMD IRQ error\n");

	fail_irq = platform_get_irq_optional(pdev, 2);
	if (fail_irq < 0 && fail_irq != -ENXIO)
		return dev_err_probe(dev, fail_irq, "bus FAIL IRQ error\n");

	alarm_irq = platform_get_irq_optional(pdev, 3);
	if (alarm_irq < 0 && alarm_irq != -ENXIO)
		return dev_err_probe(dev, alarm_irq, "bus ALARM IRQ error\n");

	bus = kzalloc(sizeof(*bus), GFP_KERNEL);
	if (!bus)
		return -ENOMEM;

	bus->dev = get_device(dev);
	kref_init(&bus->ref);
	mutex_init(&bus->lock);
	mutex_init(&bus->dma_lock);
	raw_spin_lock_init(&bus->wdt_lock);
	atomic_set(&bus->iot_gen, 0);
	BLOCKING_INIT_NOTIFIER_HEAD(&bus->iot_notifier);
	bus->ops = (struct f3rp70_bus_mmio_ops) {
		.context = bus,
		.read8 = f3rp70_bus_driver_read8,
		.read16 = f3rp70_bus_driver_read16,
		.read32 = f3rp70_bus_driver_read32,
		.write8 = f3rp70_bus_driver_write8,
		.write16 = f3rp70_bus_driver_write16,
		.write32 = f3rp70_bus_driver_write32,
	};

	ret = f3rp70_bus_driver_map_regions(pdev, bus);
	if (ret)
		goto err_put;

	ret = f3rp70_bus_access_read_system(&bus->ops, &bus->system);
	if (ret) {
		dev_err(dev, "invalid system/BIC slot identity: %d\n", ret);
		goto err_put;
	}

	ret = f3rp70_bus_irq_table_init(&bus->ops, bus->system.self_slot);
	if (ret) {
		dev_err(dev, "IRQ table initialization failed: %d\n", ret);
		goto err_put;
	}

	ret = __f3rp70_bus_publish(bus);
	if (ret) {
		dev_err(dev, "another bus owner is active: %d\n", ret);
		goto err_clear_table;
	}

	platform_set_drvdata(pdev, bus);

	/*
	 * Register M3 child devices without importing child symbols.
	 * Child drivers retrieve this owner via f3rp70_bus_get(dev->parent).
	 */
	io_irq.start = irq;
	io_irq.end = irq;
	io_irq.flags = IORESOURCE_IRQ;
	bus->io_child = platform_device_register_resndata(dev, "f3rp70-m3io",
							  PLATFORM_DEVID_NONE,
							  &io_irq, 1, NULL, 0);
	if (IS_ERR(bus->io_child)) {
		ret = PTR_ERR(bus->io_child);
		bus->io_child = NULL;
		goto err_unpublish;
	}

	if (cmd_irq >= 0) {
		cpu_irq.start = cmd_irq;
		cpu_irq.end = cmd_irq;
		cpu_irq.flags = IORESOURCE_IRQ;
	}
	bus->cpu_child = platform_device_register_resndata(dev, "f3rp70-m3cpu",
							   PLATFORM_DEVID_NONE,
							   cmd_irq >= 0 ? &cpu_irq : NULL,
							   cmd_irq >= 0 ? 1 : 0,
							   NULL, 0);
	if (IS_ERR(bus->cpu_child)) {
		ret = PTR_ERR(bus->cpu_child);
		bus->cpu_child = NULL;
		goto err_unpublish;
	}

	if (fail_irq >= 0) {
		ras_res[ras_nres++] = (struct resource) {
			.name = "fail",
			.start = fail_irq,
			.end = fail_irq,
			.flags = IORESOURCE_IRQ,
		};
	}
	if (alarm_irq >= 0) {
		ras_res[ras_nres++] = (struct resource) {
			.name = "alarm",
			.start = alarm_irq,
			.end = alarm_irq,
			.flags = IORESOURCE_IRQ,
		};
	}

	bus->ras_child = platform_device_register_resndata(dev, "f3rp70-m3ras",
							   PLATFORM_DEVID_NONE,
							   ras_nres ? ras_res : NULL,
							   ras_nres, NULL, 0);
	if (IS_ERR(bus->ras_child)) {
		ret = PTR_ERR(bus->ras_child);
		bus->ras_child = NULL;
		goto err_unpublish;
	}

	bus->wdt_child = platform_device_register_resndata(dev, "f3rp70-m3wdt",
							   PLATFORM_DEVID_NONE,
							   NULL, 0, NULL, 0);
	if (IS_ERR(bus->wdt_child)) {
		ret = PTR_ERR(bus->wdt_child);
		bus->wdt_child = NULL;
		goto err_unpublish;
	}

	dev_info(dev,
		 "ready; cpuno=%u cpumlt=%u slot=%u irq=%d cmd_irq=%d fail_irq=%d alarm_irq=%d\n",
		 bus->system.cpuno, bus->system.cpumlt,
		 bus->system.self_slot, irq, cmd_irq >= 0 ? cmd_irq : -1,
		 fail_irq >= 0 ? fail_irq : -1,
		 alarm_irq >= 0 ? alarm_irq : -1);
	return 0;

err_unpublish:
	f3rp70_bus_driver_unregister_children(bus);
	__f3rp70_bus_unpublish(bus);
	platform_set_drvdata(pdev, NULL);
err_clear_table:
	f3rp70_bus_irq_table_clear(&bus->ops);
err_put:
	__f3rp70_bus_put_internal(bus);
	return ret;
}

static void f3rp70_bus_driver_remove(struct platform_device *pdev)
{
	struct f3rp70_bus *bus = platform_get_drvdata(pdev);

	/* Synchronously remove children first so their IRQs and handles stop. */
	f3rp70_bus_driver_unregister_children(bus);
	__f3rp70_bus_unpublish(bus);
	f3rp70_bus_irq_table_clear(&bus->ops);
	platform_set_drvdata(pdev, NULL);
	__f3rp70_bus_put_internal(bus);
	dev_info(&pdev->dev, "removed\n");
}

static const struct of_device_id f3rp70_bus_driver_of_match[] = {
	{ .compatible = "ykgw,f3rp70-bus" },
	{ }
};
MODULE_DEVICE_TABLE(of, f3rp70_bus_driver_of_match);

static struct platform_driver f3rp70_bus_driver = {
	.probe = f3rp70_bus_driver_probe,
	.remove = f3rp70_bus_driver_remove,
	.driver = {
		.name = "f3rp70-bus",
		.of_match_table = f3rp70_bus_driver_of_match,
	},
};
module_platform_driver(f3rp70_bus_driver);

MODULE_DESCRIPTION("F3RP70 shared bus hardware owner");
MODULE_AUTHOR("Tombo Works");
MODULE_LICENSE("GPL");
