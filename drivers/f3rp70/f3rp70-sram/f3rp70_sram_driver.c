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
#define F3RP70_SRAM_PARTITION_NAME	"user sram"
/* 4.14 userspace ABI expects the user SRAM partition at /dev/mtd1. */
#define F3RP70_SRAM_USER_MTD_ALIAS_ID	1

static int f3rp70_sram_driver_find_partition(struct device *dev,
					     struct device_node **partition_node,
					     struct mtd_partition *partition)
{
	struct device_node *partitions;
	struct device_node *partition_np;
	struct device_node *next;
	const char *label;
	u32 reg[2];
	int ret;

	partitions = of_get_child_by_name(dev->of_node, "partitions");
	if (!partitions)
		return dev_err_probe(dev, -EINVAL,
				     "missing fixed-partitions node\n");
	if (!of_device_is_compatible(partitions, "fixed-partitions")) {
		ret = dev_err_probe(dev, -EINVAL,
				    "partitions node is not fixed-partitions\n");
		goto out_put_partitions;
	}

	partition_np = of_get_next_child(partitions, NULL);
	if (!partition_np) {
		ret = dev_err_probe(dev, -EINVAL,
				    "missing user SRAM partition\n");
		goto out_put_partitions;
	}
	/* of_get_next_child() drops its prev reference, so keep one for partition_np. */
	of_node_get(partition_np);
	next = of_get_next_child(partitions, partition_np);
	if (next) {
		of_node_put(next);
		ret = dev_err_probe(dev, -EINVAL,
				    "expected exactly one SRAM partition\n");
		goto out_put_partition;
	}

	if (of_property_count_u32_elems(partition_np, "reg") !=
		    (int)ARRAY_SIZE(reg) ||
	    of_property_read_u32_array(partition_np, "reg", reg,
				       ARRAY_SIZE(reg)) ||
	    reg[0] != F3RP70_SRAM_USER_AREA_OFFSET ||
	    reg[1] != F3RP70_SRAM_USER_AREA_SIZE ||
	    of_property_read_string(partition_np, "label", &label) ||
	    strcmp(label, F3RP70_SRAM_PARTITION_NAME) ||
	    of_property_read_bool(partition_np, "read-only") ||
	    of_alias_get_id(partition_np, "mtd") != F3RP70_SRAM_USER_MTD_ALIAS_ID) {
		ret = dev_err_probe(dev, -EINVAL,
				    "invalid user SRAM partition contract\n");
		goto out_put_partition;
	}

	partition->name = F3RP70_SRAM_PARTITION_NAME;
	partition->offset = reg[0];
	partition->size = reg[1];
	partition->of_node = partition_np;
	*partition_node = partition_np;
	of_node_put(partitions);
	return 0;

out_put_partition:
	of_node_put(partition_np);
out_put_partitions:
	of_node_put(partitions);
	return ret;
}

static int f3rp70_sram_driver_probe(struct platform_device *pdev)
{
	struct mtd_partition partition = { };
	struct device_node *partition_node;
	struct resource *resource;
	struct f3rp70_sram *sram;
	void __iomem *base;
	int ret;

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

	ret = f3rp70_sram_driver_find_partition(&pdev->dev, &partition_node, &partition);
	if (ret)
		return ret;

	sram = kzalloc(sizeof(*sram), GFP_KERNEL);
	if (!sram) {
		of_node_put(partition_node);
		return -ENOMEM;
	}

	sram->dev = get_device(&pdev->dev);
	kref_init(&sram->ref);
	mutex_init(&sram->lock);
	sram->sram_base = base;
	sram->log_base = (u8 __iomem *)base + F3RP70_SRAM_LOG_OFFSET;
	__f3rp70_sram_log_init_io(sram);
	__f3rp70_sram_mtd_init_io(sram);
	__f3rp70_sram_mtd_init_info(sram, pdev);
	refcount_set(&sram->mtd_users, 1);
	init_completion(&sram->mtd_users_released);
	WRITE_ONCE(sram->accepting_mtd, true);

	platform_set_drvdata(pdev, sram);
	ret = __f3rp70_sram_publish(sram);
	if (ret) {
		platform_set_drvdata(pdev, NULL);
		of_node_put(partition_node);
		__f3rp70_sram_put_internal(sram);
		return dev_err_probe(&pdev->dev, ret,
				     "another SRAM owner is active\n");
	}

	ret = __f3rp70_sram_mtd_register(sram, &partition);
	of_node_put(partition_node);
	if (ret) {
		__f3rp70_sram_unpublish(sram);
		__f3rp70_sram_mtd_wait_release(sram);
		platform_set_drvdata(pdev, NULL);
		__f3rp70_sram_put_internal(sram);
		return dev_err_probe(&pdev->dev, ret,
				     "failed to register user SRAM MTD\n");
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
