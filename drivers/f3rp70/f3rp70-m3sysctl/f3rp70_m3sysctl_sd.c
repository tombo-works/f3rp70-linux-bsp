// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2014-2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

#include <linux/device.h>
#include <linux/jiffies.h>
#include <linux/kernel.h>
#include <linux/mmc/card.h>
#include <linux/mmc/host.h>
#include <linux/of.h>
#include <linux/of_device.h>
#include <linux/of_platform.h>
#include <linux/platform_device.h>
#include <linux/workqueue.h>
#include <linux/string.h>

#include "f3rp70_m3sysctl_internal.h"
#include "f3rp70_syshw.h"

#define F3RP70_M3SYSCTL_SD_POLL_INTERVAL_MS 1000

static const enum f3rp70_syshw_led_id
f3rp70_m3sysctl_sd_led_ids[F3RP70_M3SYSCTL_SD_SLOT_COUNT] = {
	F3RP70_SYSHW_LED_SD1,
	F3RP70_SYSHW_LED_SD2,
};

static bool f3rp70_m3sysctl_sd_sample_needs_update(bool valid, bool previous, bool observed)
{
	return !valid || previous != observed;
}

static bool f3rp70_m3sysctl_sd_card_type_is_sd(unsigned int type)
{
	return type == MMC_TYPE_SD;
}

struct f3rp70_m3sysctl_card_scan {
	struct mmc_host *host;
	bool registered;
};

struct f3rp70_m3sysctl_host_scan {
	bool host_found;
	bool registered;
};

static int f3rp70_m3sysctl_sd_card_scan(struct device *dev, void *data)
{
	struct f3rp70_m3sysctl_card_scan *scan = data;
	struct mmc_card *card;

	if (!dev->bus || strcmp(dev->bus->name, "mmc"))
		return 0;

	card = container_of(dev, struct mmc_card, dev);
	if (card->host == scan->host && f3rp70_m3sysctl_sd_card_type_is_sd(card->type))
		scan->registered = true;
	return 0;
}

static int f3rp70_m3sysctl_sd_host_scan(struct device *dev, void *data)
{
	struct f3rp70_m3sysctl_host_scan *scan = data;
	struct f3rp70_m3sysctl_card_scan card_scan;
	struct mmc_host *host;
	int ret;

	if (!dev->class || strcmp(dev->class->name, "mmc_host"))
		return 0;

	host = container_of(dev, struct mmc_host, class_dev);
	card_scan.host = host;
	card_scan.registered = false;
	ret = device_for_each_child(&host->class_dev, &card_scan, f3rp70_m3sysctl_sd_card_scan);
	if (ret)
		return ret;

	scan->host_found = true;
	scan->registered = card_scan.registered;
	return 0;
}

static int f3rp70_m3sysctl_sd_slot_read(struct f3rp70_m3sysctl_priv *priv, unsigned int slot,
					bool *registered)
{
	struct f3rp70_m3sysctl_host_scan scan = {};
	struct platform_device *pdev;
	int ret;

	pdev = of_find_device_by_node(priv->sd_slots[slot].controller);
	if (!pdev)
		return -EAGAIN;

	ret = device_for_each_child(&pdev->dev, &scan, f3rp70_m3sysctl_sd_host_scan);
	put_device(&pdev->dev);
	if (ret)
		return ret;
	if (!scan.host_found)
		return -EAGAIN;

	*registered = scan.registered;
	return 0;
}

static void
f3rp70_m3sysctl_sd_card_registration_polling_fail_off(struct f3rp70_m3sysctl_priv *priv,
						      int error)
{
	dev_err(priv->dev, "SD card state polling failed: %d; stopping\n",
		error);
	mutex_lock(&priv->lock);
	priv->sd_polling = false;
	mutex_unlock(&priv->lock);

	__f3rp70_m3sysctl_led_update(priv,
				     BIT(F3RP70_SYSHW_LED_SD1) | BIT(F3RP70_SYSHW_LED_SD2), 0);
}

void __f3rp70_m3sysctl_sd_card_registration_polling(struct work_struct *work)
{
	struct f3rp70_m3sysctl_priv *priv =
		container_of(to_delayed_work(work), struct f3rp70_m3sysctl_priv, sd_work);
	bool registered;
	bool needs_update;
	unsigned int slot;
	int ret;

	for (slot = 0; slot < F3RP70_M3SYSCTL_SD_SLOT_COUNT; slot++) {
		ret = f3rp70_m3sysctl_sd_slot_read(priv, slot, &registered);
		if (ret == -EAGAIN) {
			bool was_on;

			mutex_lock(&priv->lock);
			was_on = priv->sd_slots[slot].sample_valid &&
				 priv->sd_slots[slot].registered;
			priv->sd_slots[slot].sample_valid = false;
			priv->sd_slots[slot].registered = false;
			mutex_unlock(&priv->lock);
			if (was_on) {
				u32 mask = BIT(f3rp70_m3sysctl_sd_led_ids[slot]);

				ret = __f3rp70_m3sysctl_led_update(priv, mask, 0);
				if (ret) {
					f3rp70_m3sysctl_sd_card_registration_polling_fail_off(priv,
											      ret);
					return;
				}
			}
			continue;
		}
		if (ret) {
			f3rp70_m3sysctl_sd_card_registration_polling_fail_off(priv, ret);
			return;
		}

		mutex_lock(&priv->lock);
		needs_update =
			f3rp70_m3sysctl_sd_sample_needs_update(priv->sd_slots[slot].sample_valid,
							       priv->sd_slots[slot].registered,
							       registered);
		priv->sd_slots[slot].sample_valid = true;
		priv->sd_slots[slot].registered = registered;
		mutex_unlock(&priv->lock);

		if (needs_update) {
			u32 mask = BIT(f3rp70_m3sysctl_sd_led_ids[slot]);

			ret = __f3rp70_m3sysctl_led_update(priv, mask, registered ? mask : 0);
			if (ret) {
				f3rp70_m3sysctl_sd_card_registration_polling_fail_off(priv, ret);
				return;
			}
		}
	}

	/* Re-arm under priv->lock so remove() cannot race after clearing sd_polling. */
	mutex_lock(&priv->lock);
	if (priv->sd_polling)
		schedule_delayed_work(&priv->sd_work,
				      msecs_to_jiffies(F3RP70_M3SYSCTL_SD_POLL_INTERVAL_MS));
	mutex_unlock(&priv->lock);
}

void __f3rp70_m3sysctl_sd_polling_targets_release(struct f3rp70_m3sysctl_priv *priv)
{
	unsigned int slot;

	for (slot = 0; slot < F3RP70_M3SYSCTL_SD_SLOT_COUNT; slot++) {
		of_node_put(priv->sd_slots[slot].controller);
		priv->sd_slots[slot].controller = NULL;
	}
}

int __f3rp70_m3sysctl_sd_polling_targets_acquire(struct f3rp70_m3sysctl_priv *priv)
{
	static const char * const properties[F3RP70_M3SYSCTL_SD_SLOT_COUNT] = {
		"ykgw,sd1-controller",
		"ykgw,sd2-controller",
	};
	unsigned int slot;

	for (slot = 0; slot < F3RP70_M3SYSCTL_SD_SLOT_COUNT; slot++) {
		struct device_node *controller;

		controller = of_parse_phandle(priv->dev->of_node,
					      properties[slot], 0);
		if (!controller) {
			dev_warn(priv->dev,
				 "SD polling target %s has a missing or invalid phandle; automatic SD LED polling unavailable\n",
				 properties[slot]);
			goto invalid;
		}
		if (!of_device_is_available(controller) ||
		    !of_device_is_compatible(controller, "arasan,sdhci-8.9a")) {
			dev_warn(priv->dev,
				 "SD polling target %s is not an available Arasan SDHCI controller; automatic SD LED polling unavailable\n",
				 properties[slot]);
			of_node_put(controller);
			goto invalid;
		}
		priv->sd_slots[slot].controller = controller;
	}

	return 0;

invalid:
	__f3rp70_m3sysctl_sd_polling_targets_release(priv);
	return -EINVAL;
}
