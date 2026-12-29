// SPDX-License-Identifier: GPL-2.0-only
/* Copyright (C) 2026 Tombo Works */

#include <linux/errno.h>
#include <linux/io.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/slab.h>

#include "f3rp70_sram_internal.h"

#define F3RP70_SRAM_LOG_OFFSET		F3RP70_SRAM_RESTORE_SIZE

static int f3rp70_sram_driver_probe(struct platform_device *pdev)
{
	struct resource *resource;
	struct f3rp70_sram *sram;
	void __iomem *base;
	int ret;

	if (!IS_ENABLED(CONFIG_MTD_OF_PARTS))
		return dev_err_probe(&pdev->dev, -EOPNOTSUPP,
				     "MTD_OF_PARTS is required for DT user SRAM partition\n");

	if (IS_ENABLED(CONFIG_MTD_PARTITIONED_MASTER))
		return dev_err_probe(&pdev->dev, -EOPNOTSUPP,
				     "partitioned master would expose SRAM parent\n");

	resource = platform_get_resource(pdev, IORESOURCE_MEM, 0);
	if (!resource || resource_size(resource) != F3RP70_SRAM_TOTAL_SIZE)
		return dev_err_probe(&pdev->dev, -EINVAL,
				     "SRAM resource must be 8 MiB\n");

	base = devm_ioremap_resource(&pdev->dev, resource);
	if (IS_ERR(base))
		return dev_err_probe(&pdev->dev, PTR_ERR(base),
				     "failed to map SRAM resource\n");

	sram = kzalloc(sizeof(*sram), GFP_KERNEL);
	if (!sram)
		return -ENOMEM;

	sram->dev = get_device(&pdev->dev);
	kref_init(&sram->ref);
	mutex_init(&sram->lock);
	sram->sram_base = base;
	sram->log_base = (u8 __iomem *)base + F3RP70_SRAM_LOG_OFFSET;
	__f3rp70_sram_log_init_io(sram);
	__f3rp70_sram_mtd_init_info(sram, pdev);
	refcount_set(&sram->mtd_users, 1);
	init_completion(&sram->mtd_users_released);

	platform_set_drvdata(pdev, sram);
	ret = __f3rp70_sram_publish(sram);
	if (ret) {
		platform_set_drvdata(pdev, NULL);
		__f3rp70_sram_put_internal(sram);
		return dev_err_probe(&pdev->dev, ret,
				     "another SRAM owner is active\n");
	}

	ret = __f3rp70_sram_mtd_register(sram);
	if (ret) {
		__f3rp70_sram_unpublish(sram);
		__f3rp70_sram_mtd_wait_release(sram);
		platform_set_drvdata(pdev, NULL);
		__f3rp70_sram_put_internal(sram);
		return dev_err_probe(&pdev->dev, ret,
				     "failed to register user SRAM MTD\n");
	}

	/*
	 * Fail closed if ofpart did not register a DT partition: otherwise
	 * mtd_device_parse_register() silently falls back to exposing the
	 * unpartitioned master device without the /dev/mtd1 alias contract.
	 */
	if (!mtd_has_partitions(&sram->mtd)) {
		__f3rp70_sram_unpublish(sram);
		__f3rp70_sram_mtd_wait_release(sram);
		ret = __f3rp70_sram_mtd_unregister(sram);
		if (ret)
			dev_err(&pdev->dev,
				"failed to unregister unpartitioned SRAM MTD: %d\n",
				ret);
		platform_set_drvdata(pdev, NULL);
		__f3rp70_sram_put_internal(sram);
		return dev_err_probe(&pdev->dev, -EINVAL,
				     "missing DT user SRAM partition\n");
	}

	dev_info(&pdev->dev, "ready; log owner and user MTD\n");
	return 0;
}

static void f3rp70_sram_driver_remove(struct platform_device *pdev)
{
	struct f3rp70_sram *sram = platform_get_drvdata(pdev);
	int ret;

	__f3rp70_sram_unpublish(sram);
	/*
	 * Wait for active MTD users to close before unregistering so
	 * mtd_device_unregister() cannot fail with -EBUSY and leave
	 * sram->mtd registered after driver teardown.
	 */
	__f3rp70_sram_mtd_wait_release(sram);
	ret = __f3rp70_sram_mtd_unregister(sram);
	if (ret)
		dev_err(&pdev->dev, "failed to unregister user SRAM MTD: %d\n",
			ret);
	platform_set_drvdata(pdev, NULL);
	__f3rp70_sram_put_internal(sram);
}

static const struct of_device_id f3rp70_sram_driver_of_match[] = {
	{ .compatible = "ykgw,f3rp70-sram-log" },
	{ }
};
MODULE_DEVICE_TABLE(of, f3rp70_sram_driver_of_match);

static struct platform_driver f3rp70_sram_driver = {
	.probe = f3rp70_sram_driver_probe,
	.remove = f3rp70_sram_driver_remove,
	.driver = {
		.name = "f3rp70-sram-log",
		.of_match_table = f3rp70_sram_driver_of_match,
	},
};
module_platform_driver(f3rp70_sram_driver);

MODULE_DESCRIPTION("F3RP70 SRAM log and MTD owner");
MODULE_AUTHOR("Tombo Works");
MODULE_LICENSE("GPL");
