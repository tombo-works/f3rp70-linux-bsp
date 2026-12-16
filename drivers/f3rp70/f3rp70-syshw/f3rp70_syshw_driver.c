// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2014-2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

/* System register ownership extracted from the F3RP70 system control driver. */

#include <linux/gpio/consumer.h>
#include <linux/ioport.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/slab.h>

#include "f3rp70_syshw_internal.h"

static void __iomem *
f3rp70_syshw_driver_ioremap_region(struct platform_device *pdev,
				   const char *name,
				   resource_size_t min_size,
				   bool optional,
				   u64 *phys_base)
{
	struct resource *res;

	res = platform_get_resource_byname(pdev, IORESOURCE_MEM, name);
	if (!res)
		return optional ? NULL : ERR_PTR(-EINVAL);
	if (resource_size(res) < min_size)
		return ERR_PTR(-EINVAL);
	if (phys_base)
		*phys_base = (u64)res->start;
	return devm_ioremap_resource(&pdev->dev, res);
}

static int f3rp70_syshw_driver_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct f3rp70_syshw *syshw;
	unsigned int i;
	int error;

	syshw = kzalloc(sizeof(*syshw), GFP_KERNEL);
	if (!syshw)
		return -ENOMEM;
	syshw->dev = get_device(dev);
	kref_init(&syshw->ref);
	mutex_init(&syshw->lock);
	syshw->reg_led = f3rp70_syshw_driver_ioremap_region(pdev, "led",
							    F3RP70_SYSHW_LED_REGION_SIZE,
							    false, NULL);
	if (IS_ERR(syshw->reg_led)) {
		error = PTR_ERR(syshw->reg_led);
		goto fail;
	}
	syshw->reg_bic = f3rp70_syshw_driver_ioremap_region(pdev, "bic",
							    F3RP70_SYSHW_BIC_REGION_SIZE,
							    false, NULL);
	if (IS_ERR(syshw->reg_bic)) {
		error = PTR_ERR(syshw->reg_bic);
		goto fail;
	}
	syshw->reg_brm = f3rp70_syshw_driver_ioremap_region(pdev, "brm",
							    F3RP70_SYSHW_BRM_REGION_SIZE,
							    true,
							    &syshw->brm_phys_base);
	if (IS_ERR(syshw->reg_brm)) {
		error = PTR_ERR(syshw->reg_brm);
		goto fail;
	}
	for (i = 0; i < ARRAY_SIZE(syshw->rotsw); i++) {
		syshw->rotsw[i] = devm_gpiod_get_index(dev, "rotsw", i, GPIOD_IN);
		if (IS_ERR(syshw->rotsw[i])) {
			error = PTR_ERR(syshw->rotsw[i]);
			goto fail;
		}
	}
	__f3rp70_syshw_init_hw(syshw);
	error = __f3rp70_syshw_publish(syshw);
	if (error)
		goto fail;
	platform_set_drvdata(pdev, syshw);
	syshw->m3sysctl = platform_device_register_data(dev, "f3rp70-m3sysctl",
							PLATFORM_DEVID_NONE,
							NULL, 0);
	if (IS_ERR(syshw->m3sysctl)) {
		error = PTR_ERR(syshw->m3sysctl);
		__f3rp70_syshw_unpublish(syshw);
		platform_set_drvdata(pdev, NULL);
		goto fail;
	}
	dev_info(dev, "system resources ready\n");
	return 0;
fail:
	__f3rp70_syshw_put_internal(syshw);
	return dev_err_probe(dev, error, "system resource probe failed\n");
}

static void f3rp70_syshw_driver_remove(struct platform_device *pdev)
{
	struct f3rp70_syshw *syshw = platform_get_drvdata(pdev);

	/* Consumer links are drained by driver core; keep HW live for child stop. */
	platform_device_unregister(syshw->m3sysctl);
	__f3rp70_syshw_unpublish(syshw);
	platform_set_drvdata(pdev, NULL);
	__f3rp70_syshw_put_internal(syshw);
}

static const struct of_device_id f3rp70_syshw_driver_match[] = {
	{ .compatible = "ykgw,f3rp70-syshw" },
	{ }
};
MODULE_DEVICE_TABLE(of, f3rp70_syshw_driver_match);

static struct platform_driver f3rp70_syshw_driver = {
	.probe = f3rp70_syshw_driver_probe,
	.remove = f3rp70_syshw_driver_remove,
	.driver = {
		.name = "f3rp70-syshw",
		.of_match_table = f3rp70_syshw_driver_match,
	},
};
module_platform_driver(f3rp70_syshw_driver);

MODULE_DESCRIPTION("F3RP70 system register resource owner");
MODULE_AUTHOR("Tombo Works");
MODULE_LICENSE("GPL");
