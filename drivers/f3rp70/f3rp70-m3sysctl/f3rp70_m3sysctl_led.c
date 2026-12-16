// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2014-2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

#include <linux/device.h>
#include <linux/kernel.h>
#include <linux/leds.h>
#include <linux/platform_device.h>
#include <linux/slab.h>

#include "f3rp70_m3sysctl_internal.h"
#include "f3rp70_syshw.h"

static int f3rp70_m3sysctl_led_set_blocking(struct led_classdev *cdev,
					    enum led_brightness brightness)
{
	struct f3rp70_m3sysctl_led *led =
		container_of(cdev, struct f3rp70_m3sysctl_led, cdev);
	struct f3rp70_syshw *owner = led->owner;
	int error;

	if (brightness > LED_ON)
		return -EINVAL;

	error = f3rp70_syshw_update_leds(owner, BIT(led->id),
					 brightness ? BIT(led->id) : 0);
	return error;
}

static enum led_brightness f3rp70_m3sysctl_led_get(struct led_classdev *cdev)
{
	struct f3rp70_m3sysctl_led *led =
		container_of(cdev, struct f3rp70_m3sysctl_led, cdev);
	struct f3rp70_syshw *owner = led->owner;
	u32 values;
	int error;

	error = f3rp70_syshw_read_leds(owner, &values);
	if (error) {
		dev_err_ratelimited(led->dev, "LED read failed: %d\n", error);
		return LED_OFF;
	}
	return !!(values & BIT(led->id));
}

/*
 * Hardware serialization is owned by f3rp70-syshw and sysfs reads always query
 * hardware via brightness_get(), so avoid nested cdev.led_access locks here.
 */
int __f3rp70_m3sysctl_led_update(struct f3rp70_m3sysctl_priv *priv, u32 mask, u32 values)
{
	int error;

	if (!mask)
		return 0;

	error = f3rp70_syshw_update_leds(priv->owner, mask, values);
	if (error)
		dev_err_ratelimited(priv->dev, "LED update failed: %d\n", error);
	return error;
}

int __f3rp70_m3sysctl_led_register(struct f3rp70_m3sysctl_priv *priv)
{
	static const char * const names[F3RP70_SYSHW_LED_COUNT] = {
		"run", "alm", "err", "u1", "u2", "u3", "os", "sd1", "sd2",
	};
	struct resource *led_resource;
	unsigned int id;
	int ret;

	led_resource = platform_get_resource_byname(to_platform_device(priv->dev),
						    IORESOURCE_MEM, "led");
	if (!led_resource) {
		dev_err(priv->dev, "Missing LED memory resource\n");
		return -EINVAL;
	}

	for (id = 0; id < F3RP70_SYSHW_LED_COUNT; id++) {
		struct f3rp70_m3sysctl_led *led = &priv->leds[id];
		const char *name;

		name = devm_kasprintf(priv->api, GFP_KERNEL,
				      "%llx.m3sysctl::%s",
				      (unsigned long long)led_resource->start,
				      names[id]);
		if (!name)
			return -ENOMEM;

		led->owner = priv->owner;
		led->dev = priv->dev;
		led->id = id;
		led->cdev.name = name;
		led->cdev.max_brightness = LED_ON;
		/*
		 * Keep RUN/ALM/ERR/U1..3/OS states across remove/shutdown because
		 * status LEDs are shared with m3cpu/m3io/userspace; SD1/SD2 are
		 * explicitly cleared on remove().
		 */
		led->cdev.flags = LED_RETAIN_AT_SHUTDOWN;
		led->cdev.brightness_set_blocking = f3rp70_m3sysctl_led_set_blocking;
		led->cdev.brightness_get = f3rp70_m3sysctl_led_get;

		ret = led_classdev_register(priv->dev, &led->cdev);
		if (ret)
			return ret;
		priv->leds_registered++;
	}

	return 0;
}

void __f3rp70_m3sysctl_led_unregister(struct f3rp70_m3sysctl_priv *priv)
{
	while (priv->leds_registered)
		led_classdev_unregister(&priv->leds[--priv->leds_registered].cdev);
}
