// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2014-2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

/* f3rp70_m3sysctl_driver.c - F3RP70 System Control Driver */

#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/of_platform.h>
#include <linux/platform_device.h>
#include <linux/slab.h>
#include <linux/workqueue.h>

#include "f3rp70_m3sysctl_internal.h"
#include "f3rp70_sram.h"
#include "f3rp70_syshw.h"

static int f3rp70_m3sysctl_driver_acquire_sram(struct device *dev,
					       struct f3rp70_m3sysctl_priv *priv)
{
	struct device_node *sram_node;
	struct platform_device *sram_pdev;
	struct device_link *link;
	int ret;

	sram_node = of_parse_phandle(priv->dev->of_node, "ykgw,sram", 0);
	if (!sram_node)
		return 0;

	sram_pdev = of_find_device_by_node(sram_node);
	of_node_put(sram_node);
	if (!sram_pdev)
		return -EPROBE_DEFER;

	/*
	 * Acquire the SRAM owner before device_link_add() so an unbound
	 * supplier during built-in (=y) boot returns -EPROBE_DEFER cleanly
	 * instead of failing device_link_add() with -ENOMEM.
	 */
	ret = f3rp70_sram_get(&sram_pdev->dev, &priv->sram);
	if (ret) {
		put_device(&sram_pdev->dev);
		return ret;
	}

	link = device_link_add(dev, &sram_pdev->dev, DL_FLAG_AUTOREMOVE_CONSUMER);
	put_device(&sram_pdev->dev);
	if (!link) {
		f3rp70_sram_put(priv->sram);
		priv->sram = NULL;
		return -ENOMEM;
	}
	return 0;
}

void __f3rp70_m3sysctl_driver_priv_free(struct kref *ref)
{
	struct f3rp70_m3sysctl_priv *priv =
		container_of(ref, struct f3rp70_m3sysctl_priv, ref);

	mutex_destroy(&priv->lifetime_lock);
	mutex_destroy(&priv->lock);
	kfree(priv);
}

static int f3rp70_m3sysctl_driver_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct f3rp70_m3sysctl_priv *priv;
	int ret;
	bool sd_polling_targets_acquired;

	if (!dev->parent)
		return dev_err_probe(dev, -EINVAL, "system resource parent missing\n");
	priv = kzalloc(sizeof(*priv), GFP_KERNEL);
	if (!priv)
		return -ENOMEM;

	priv->dev = dev->parent;
	priv->api = dev;
	kref_init(&priv->ref);
	mutex_init(&priv->lock);
	mutex_init(&priv->lifetime_lock);
	INIT_DELAYED_WORK(&priv->sd_work,
			  __f3rp70_m3sysctl_sd_card_registration_polling);

	ret = f3rp70_syshw_get(dev->parent, &priv->owner);
	if (ret)
		goto err_free_priv;
	ret = f3rp70_m3sysctl_driver_acquire_sram(dev, priv);
	if (ret)
		goto err_free_priv;
	ret = f3rp70_syshw_update_leds(priv->owner,
				       BIT(F3RP70_SYSHW_LED_SD1) | BIT(F3RP70_SYSHW_LED_SD2), 0);
	if (ret)
		goto err_free_priv;

	sd_polling_targets_acquired =
		!__f3rp70_m3sysctl_sd_polling_targets_acquire(priv);

	ret = __f3rp70_m3sysctl_led_register(priv);
	if (ret) {
		dev_err(dev, "Failed to register LED class devices: %d\n", ret);
		goto err_cleanup;
	}

	/* Register misc character device with a dynamic minor */
	priv->misc.minor = MISC_DYNAMIC_MINOR;
	priv->misc.name  = "m3sysctl";
	priv->misc.fops  = &__f3rp70_m3sysctl_chrdev_fops;
	priv->misc.parent = priv->dev;
	priv->misc.mode  = 0666;

	ret = misc_register(&priv->misc);
	if (ret) {
		dev_err(dev, "Failed to register miscdevice: %d\n", ret);
		goto err_cleanup;
	}

	__f3rp70_m3sysctl_log_register(priv);

	platform_set_drvdata(pdev, priv);
	if (sd_polling_targets_acquired) {
		mutex_lock(&priv->lock);
		priv->sd_polling = true;
		mutex_unlock(&priv->lock);
		schedule_delayed_work(&priv->sd_work, 0);
	}

	dev_info(dev, "ready; minor=%d\n",
		 priv->misc.minor);
	return 0;

err_cleanup:
	__f3rp70_m3sysctl_led_unregister(priv);
	__f3rp70_m3sysctl_sd_polling_targets_release(priv);
err_free_priv:
	f3rp70_sram_put(priv->sram);
	f3rp70_syshw_put(priv->owner);
	kref_put(&priv->ref, __f3rp70_m3sysctl_driver_priv_free);
	return dev_err_probe(dev, ret, "system API probe failed\n");
}

static void f3rp70_m3sysctl_driver_remove(struct platform_device *pdev)
{
	struct f3rp70_m3sysctl_priv *priv = platform_get_drvdata(pdev);

	/*
	 * Tear down in strict reverse of probe(): stop SD work -> remove
	 * /proc/m3log -> deregister /dev/m3sysctl & mark removing -> turn off
	 * SD LEDs & unregister LED class devices -> release targets/handles.
	 */
	mutex_lock(&priv->lock);
	priv->sd_polling = false;
	mutex_unlock(&priv->lock);
	cancel_delayed_work_sync(&priv->sd_work);

	__f3rp70_m3sysctl_log_unregister(priv);
	misc_deregister(&priv->misc);
	mutex_lock(&priv->lifetime_lock);
	priv->removing = true;
	mutex_unlock(&priv->lifetime_lock);

	__f3rp70_m3sysctl_led_update(priv,
				     BIT(F3RP70_SYSHW_LED_SD1) | BIT(F3RP70_SYSHW_LED_SD2), 0);
	__f3rp70_m3sysctl_led_unregister(priv);

	__f3rp70_m3sysctl_sd_polling_targets_release(priv);
	f3rp70_sram_put(priv->sram);
	priv->sram = NULL;
	f3rp70_syshw_put(priv->owner);
	priv->owner = NULL;
	platform_set_drvdata(pdev, NULL);
	dev_info(&pdev->dev, "removed\n");
	kref_put(&priv->ref, __f3rp70_m3sysctl_driver_priv_free);
}

static struct platform_driver f3rp70_m3sysctl_driver = {
	.probe  = f3rp70_m3sysctl_driver_probe,
	.remove = f3rp70_m3sysctl_driver_remove,
	.driver = {
		.name           = "f3rp70-m3sysctl",
	},
};

module_platform_driver(f3rp70_m3sysctl_driver);

MODULE_DESCRIPTION("F3RP70 System Control Driver");
MODULE_AUTHOR("Tombo Works");
MODULE_LICENSE("GPL");
